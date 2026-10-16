/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (C) 2019-2021, Raspberry Pi Ltd
 *
 * Raspberry Pi VC4/BCM2835 ISP IPA.
 */

#include <algorithm>
#include <cmath>
#include <optional>
#include <string.h>
#include <sys/mman.h>

#include <linux/cisp-lite.h>
#include <linux/v4l2-controls.h>

#include <libcamera/base/log.h>
#include <libcamera/base/span.h>
#include <libcamera/base/utils.h>
#include <libcamera/control_ids.h>
#include <libcamera/geometry.h>
#include <libcamera/ipa/ipa_module_info.h>

#include "common/ipa_base.h"
#include "controller/af_algorithm.h"
#include "controller/af_status.h"
#include "controller/agc_algorithm.h"
#include "controller/alsc_status.h"
#include "controller/awb_status.h"
#include "controller/black_level_status.h"
#include "controller/ccm_status.h"
#include "controller/contrast_status.h"
#include "controller/denoise_algorithm.h"
#include "controller/denoise_status.h"
#include "controller/dpc_status.h"
#include "controller/geq_status.h"
#include "controller/lux_status.h"
#include "controller/noise_status.h"
#include "controller/sharpen_status.h"

namespace libcamera {

LOG_DECLARE_CATEGORY(IPARPI)

namespace ipa::RPi {

class IpaVc4 final : public IpaBase
{
public:
	IpaVc4()
		: IpaBase(), lsTable_(nullptr), tdnActive_(false), tdnReset_(true)
	{
		lastAwbStatus_.gainR = 1.0;
		lastAwbStatus_.gainG = 1.0;
		lastAwbStatus_.gainB = 1.0;
	}

	~IpaVc4()
	{
		if (lsTable_)
			munmap(lsTable_, MaxLsGridSize);
	}

private:
	int32_t platformInit(const InitParams &params, InitResult *result) override;
	int32_t platformStart(const ControlList &controls, StartResult *result) override;
	int32_t platformConfigure(const ConfigParams &params, ConfigResult *result) override;

	void platformPrepareIsp(const PrepareParams &params, RPiController::Metadata &rpiMetadata) override;
	void platformPrepareAgc([[maybe_unused]] RPiController::Metadata &rpiMetadata) override;
	RPiController::StatisticsPtr platformProcessStats(Span<uint8_t> mem) override;

	void handleControls(const ControlList &controls) override;
	bool validateIspControls();

	void applyAWB(const struct AwbStatus *awbStatus, ControlList &ctrls);
	void applyDG(double digitalGain, const struct AwbStatus *awbStatus, ControlList &ctrls);
	void applyCCM(const struct CcmStatus *ccmStatus, ControlList &ctrls);
	void applyBlackLevel(const struct BlackLevelStatus *blackLevelStatus, ControlList &ctrls);
	void applyGamma(const struct ContrastStatus *contrastStatus, ControlList &ctrls);
	void applyGEQ(const struct GeqStatus *geqStatus, ControlList &ctrls);
	void applyDenoise(const struct DenoiseStatus *denoiseStatus, ControlList &ctrls,
			  bool consumeTdnReset);
	void applySharpen(const struct SharpenStatus *sharpenStatus, ControlList &ctrls);
	void applyDPC(const struct DpcStatus *dpcStatus, ControlList &ctrls);
	void applyLS(const struct AlscStatus *lsStatus, ControlList &ctrls);
	void applyAF(const struct AfStatus *afStatus, ControlList &lensCtrls);
	void applyAfStatsCfg(ControlList &ctrls,
			     Span<const Rectangle> windows = {});
	// void resampleTable(uint16_t dest[], const std::vector<double> &src, int destW, int destH);

	/* VC4 ISP controls. */
	ControlInfoMap ispCtrls_;
	ControlList ctrls_;

	/* LS table allocation passed in from the pipeline handler. */
	SharedFD lsTableHandle_;
	void *lsTable_;

	/* Remember the most recent AWB values. */
	AwbStatus lastAwbStatus_;

	/*
	 * Unset means rpicam "auto": bnr off, ynr off, cnr off, tdn on.
	 * NoiseReductionModeOff:                   all off
	 * NoiseReductionModeMinimal (cdn_off):     bnr on, ynr off, cnr off, tdn on
	 * NoiseReductionModeFast (cdn_fast):       bnr on, ynr on,  cnr 2,   tdn on
	 * NoiseReductionModeHighQuality (cdn_hq):  bnr on, ynr on,  cnr 4,   tdn on
	 * TDN links cannot change while streaming, so tdnActive_ follows the
	 * mode passed to start() for the whole session.
	 */
	std::optional<int32_t> nrMode_;
	bool tdnActive_;
	bool tdnReset_;
};

int32_t IpaVc4::platformInit([[maybe_unused]] const InitParams &params, [[maybe_unused]] InitResult *result)
{
	const std::string &target = controller_.getTarget();

	if (target != "bcm2835") {
		LOG(IPARPI, Error)
			<< "Tuning data file target returned \"" << target << "\""
			<< ", expected \"bcm2835\"";
		return -EINVAL;
	}

	return 0;
}

int32_t IpaVc4::platformStart(const ControlList &controls,
			      [[maybe_unused]] StartResult *result)
{
	/*
	 * Program denoise before the pipeline streams. TDN in particular must
	 * already be enabled if its media links were turned on, otherwise the
	 * reference DMA pushes data the IP will not take.
	 */
	nrMode_ = controls.get(controls::draft::NoiseReductionMode);
	tdnActive_ = !nrMode_ || *nrMode_ != controls::draft::NoiseReductionModeOff;
	tdnReset_ = true;
	if (!ispCtrls_.empty()) {
		DenoiseStatus status = {};
		ControlList ctrls(ispCtrls_);
		applyDenoise(&status, ctrls, false);
		if (!ctrls.empty())
			setIspControls.emit(ctrls);
	}

	RPiController::AfAlgorithm *af = dynamic_cast<RPiController::AfAlgorithm *>(
		controller_.getAlgorithm("af"));
	if (!af) {
		LOG(IPARPI, Warning)
			<< "No rpi.af in tuning file — AF stats only, lens will not move";
		return 0;
	}

	/*
	 * Shared rpi.af (same as PiSP) defaults to Manual and will not hunt
	 * until AfModeAuto/Continuous. CISP has no PDAF, so start a CDAF scan
	 * unless the application already chose a mode.
	 */
	if (!controls.contains(controls::AF_MODE) &&
	    af->getMode() == RPiController::AfAlgorithm::AfModeManual)
		af->setMode(RPiController::AfAlgorithm::AfModeContinuous);

	if (!af->getLensPosition()) {
		int32_t hwpos = 0;
		if (af->setLensPosition(af->getDefaultLensPosition(), &hwpos, true)) {
			ControlList lensCtrls(lensCtrls_);
			lensCtrls.set(V4L2_CID_FOCUS_ABSOLUTE, hwpos);
			if (!lensCtrls.empty())
				setLensControls.emit(lensCtrls);
			LOG(IPARPI, Debug) << "AF start lens pos " << hwpos;
		}
	}

	return 0;
}

int32_t IpaVc4::platformConfigure(const ConfigParams &params, [[maybe_unused]] ConfigResult *result)
{
	ispCtrls_ = params.ispControls;
	ctrls_ = ControlList(ispCtrls_);
	if (!validateIspControls()) {
		LOG(IPARPI, Error) << "ISP control validation failed.";
		return -1;
	}

	/* Store the lens shading table pointer and handle if available. */
	if (params.lsTableHandle.isValid()) {
		/* Remove any previous table, if there was one. */
		if (lsTable_) {
			munmap(lsTable_, MaxLsGridSize);
			lsTable_ = nullptr;
		}

		/* Map the LS table buffer into user space. */
		lsTableHandle_ = std::move(params.lsTableHandle);
		if (lsTableHandle_.isValid()) {
			lsTable_ = mmap(nullptr, MaxLsGridSize, PROT_READ | PROT_WRITE,
					MAP_SHARED, lsTableHandle_.get(), 0);

			if (lsTable_ == MAP_FAILED) {
				LOG(IPARPI, Error) << "dmaHeap mmap failure for LS table.";
				lsTable_ = nullptr;
			}
		}
	}

	/* Program the single CISP AF ROI (default: centre window). */
	applyAfStatsCfg(ctrls_);

	return 0;
}

void IpaVc4::platformPrepareIsp([[maybe_unused]] const PrepareParams &params,
				RPiController::Metadata &rpiMetadata)
{
	ControlList &ctrls = ctrls_;

	/* Lock the metadata buffer to avoid constant locks/unlocks. */
	std::unique_lock<RPiController::Metadata> lock(rpiMetadata);

	AwbStatus *awbStatus = rpiMetadata.getLocked<AwbStatus>("awb.status");
	if (awbStatus) {
		applyAWB(awbStatus, ctrls);
		lastAwbStatus_ = *awbStatus;
	}

	CcmStatus *ccmStatus = rpiMetadata.getLocked<CcmStatus>("ccm.status");
	if (ccmStatus)
		applyCCM(ccmStatus, ctrls);

	AlscStatus *lsStatus = rpiMetadata.getLocked<AlscStatus>("alsc.status");
	if (lsStatus)
		applyLS(lsStatus, ctrls);

	ContrastStatus *contrastStatus = rpiMetadata.getLocked<ContrastStatus>("contrast.status");
	if (contrastStatus)
		applyGamma(contrastStatus, ctrls);

	BlackLevelStatus *blackLevelStatus = rpiMetadata.getLocked<BlackLevelStatus>("black_level.status");
	if (blackLevelStatus)
		applyBlackLevel(blackLevelStatus, ctrls);

	GeqStatus *geqStatus = rpiMetadata.getLocked<GeqStatus>("geq.status");
	if (geqStatus)
		applyGEQ(geqStatus, ctrls);

	DenoiseStatus *denoiseStatus = rpiMetadata.getLocked<DenoiseStatus>("denoise.status");
	if (denoiseStatus)
		applyDenoise(denoiseStatus, ctrls, true);

	SharpenStatus *sharpenStatus = rpiMetadata.getLocked<SharpenStatus>("sharpen.status");
	if (sharpenStatus)
		applySharpen(sharpenStatus, ctrls);

	DpcStatus *dpcStatus = rpiMetadata.getLocked<DpcStatus>("dpc.status");
	if (dpcStatus)
		applyDPC(dpcStatus, ctrls);

	const AfStatus *afStatus = rpiMetadata.getLocked<AfStatus>("af.status");
	if (afStatus) {
		ControlList lensctrls(lensCtrls_);
		applyAF(afStatus, lensctrls);
		if (!lensctrls.empty())
			setLensControls.emit(lensctrls);
	}
}

void IpaVc4::platformPrepareAgc(RPiController::Metadata &rpiMetadata)
{
	AgcStatus *delayedAgcStatus = rpiMetadata.getLocked<AgcStatus>("agc.delayed_status");
	double digitalGain = delayedAgcStatus ? delayedAgcStatus->digitalGain : agcStatus_.digitalGain;
	AwbStatus *awbStatus = rpiMetadata.getLocked<AwbStatus>("awb.status");

	applyDG(digitalGain, awbStatus, ctrls_);

	setIspControls.emit(ctrls_);
	ctrls_ = ControlList(ispCtrls_);
}

RPiController::StatisticsPtr IpaVc4::platformProcessStats(Span<uint8_t> mem)
{
	using namespace RPiController;

	const struct cisp_lite_stat_result *stats = reinterpret_cast<struct cisp_lite_stat_result *>(mem.data());
	StatisticsPtr statistics = std::make_shared<Statistics>(Statistics::AgcStatsPos::PreWb,
								Statistics::ColourStatsPos::PostLsc);
	const Controller::HardwareConfig &hw = controller_.getHardwareConfig();
	unsigned int i;

	for (i = 0; i < 4; i++) {
		LOG(IPARPI, Debug) << "STAT_AE  sum[" << i << "]:" << stats->ae.sum[i] << " cnt[" << i << "]:" << stats->ae.cnt[i] \
			<< " avg[" << i << "]:" << (float)stats->ae.sum[i] / stats->ae.cnt[i];
	}
	for (i = 0; i < 3; i++) {
		LOG(IPARPI, Debug) << "STAT_AWB sum[" << i << "]:" << stats->awb.sum[i] << " cnt[" << i << "]:" << stats->awb.cnt[i] \
			<< " avg[" << i << "]:" << (float)stats->awb.sum[i] / stats->awb.cnt[i];
	}
	uint64_t fv = stats->af.fv[0] + stats->af.fv[1];
	uint64_t cnt = stats->af.cnt[0] + stats->af.cnt[1];
	uint64_t fom = cnt ? fv / cnt : 0;
	LOG(IPARPI, Debug) << "STAT_AF  fv_h:" << stats->af.fv[0]
			   << " fv_v:" << stats->af.fv[1]
			   << " cnt_h:" << stats->af.cnt[0]
			   << " cnt_v:" << stats->af.cnt[1]
			   << " fom:" << fom;
#if 0
	for (i = 0; i < CISP_LITE_AE_HIST_BIN_NUM; i++) {
		LOG(IPARPI, Debug) << "STAT_AE  hist[" << i << "]:" << stats->ae.hist[i] << "," << stats->ae.hist[CISP_LITE_AE_HIST_BIN_NUM*1+i] \
			<< "," << stats->ae.hist[CISP_LITE_AE_HIST_BIN_NUM*2+i] << "," << stats->ae.hist[CISP_LITE_AE_HIST_BIN_NUM*3+i];
	}
#endif
	/* RGB histograms are not used, so do not populate them. */
	uint64_t g_hist[CISP_LITE_AE_HIST_BIN_NUM] = {0};
	for (i = 0; i < CISP_LITE_AE_HIST_BIN_NUM; i++) {
		g_hist[i] = stats->ae.hist[CISP_LITE_AE_HIST_BIN_NUM * 1 + i] + stats->ae.hist[CISP_LITE_AE_HIST_BIN_NUM * 2 + i];
	}
	statistics->yHist = RPiController::Histogram(g_hist, CISP_LITE_AE_HIST_BIN_NUM);

	/* All region sums are based on a 16-bit normalised pipeline bit-depth. */
#define TOP_RAW_PIX_W                12    /*sensor / DPC / BLC / HDR in*/
#define TOP_HDR_PIX_W                16    /*after HDR merge, until DRC*/
#define TOP_SDR_PIX_W                8     /*after DRC bit depth*/
	unsigned int awbScale = Statistics::NormalisationFactorPow2 - TOP_HDR_PIX_W;
	unsigned int agcScale = Statistics::NormalisationFactorPow2 - TOP_RAW_PIX_W;

	statistics->awbRegions.init(hw.awbRegions);
	for (i = 0; i < statistics->awbRegions.numRegions(); i++) {
		//XXX 16x12 zone same with one awb_stat
		statistics->awbRegions.set(i, { { stats->awb.sum[0] << awbScale,
						  stats->awb.sum[1] << awbScale,
						  stats->awb.sum[2] << awbScale },
						(uint32_t)stats->awb.cnt[1],
						0 /*notused*/ });
	}

	RPiController::AgcAlgorithm *agc = dynamic_cast<RPiController::AgcAlgorithm *>(
		controller_.getAlgorithm("agc"));
	if (!agc) {
		LOG(IPARPI, Debug) << "No AGC algorithm - not copying statistics";
		statistics->agcRegions.init(0);
	} else {
		RgbySums fullImage;
		uint32_t countedSum = 0;
		uint32_t notCountedSum = 0;
		/* We're going to pretend there's a floating region where we will put a full image Y sum. */
		const unsigned int numFloating = 1;

		statistics->agcRegions.init(hw.agcRegions, numFloating);
		const std::vector<double> &weights = agc->getWeights();
		for (i = 0; i < statistics->agcRegions.numRegions(); i++) {
			//XXX 15 zones same with one ae_stat
			uint64_t rSum = (stats->ae.sum[0] << agcScale) * weights[i];
			uint64_t gSum = (((stats->ae.sum[1] + stats->ae.sum[2]) / 2) << agcScale) * weights[i];
			uint64_t bSum = (stats->ae.sum[3] << agcScale) * weights[i];
			uint32_t counted = stats->ae.cnt[1] * weights[i];
			uint32_t notcounted = 0 * weights[i]; //not used
			statistics->agcRegions.set(i, { { rSum, gSum, bSum },
							counted,
							notcounted });

			/* Accumulate values for the full image Y sum. */
			fullImage.rSum += stats->ae.sum[0] << agcScale;
			fullImage.gSum += ((stats->ae.sum[1] + stats->ae.sum[2]) / 2) << agcScale;
			fullImage.bSum += stats->ae.sum[3] << agcScale;
			countedSum += stats->ae.cnt[1];
			notCountedSum += 0;
		}

		/* The "floating" region has the Y sum for the entire image. */
		fullImage.ySum = fullImage.rSum * lastAwbStatus_.gainR * 0.299 +
				 fullImage.gSum * lastAwbStatus_.gainG * 0.587 +
				 fullImage.bSum * lastAwbStatus_.gainB * 0.114;
		statistics->agcRegions.setFloating(0, { fullImage, countedSum, notCountedSum });
	}

	/*
	 * CISP AF is a single ROI. Mean squared gradient is the CDAF FoM,
	 * independent of ROI size: (FV_H + FV_V) / (CNT_H + CNT_V).
	 */
	statistics->focusRegions.init({ 1, 1 });
	statistics->focusRegions.set(0, { fom, 0, 0 });

	return statistics;
}

void IpaVc4::handleControls(const ControlList &controls)
{
	static const std::map<int32_t, RPiController::DenoiseMode> DenoiseModeTable = {
		{ controls::draft::NoiseReductionModeOff, RPiController::DenoiseMode::Off },
		{ controls::draft::NoiseReductionModeFast, RPiController::DenoiseMode::ColourFast },
		{ controls::draft::NoiseReductionModeHighQuality, RPiController::DenoiseMode::ColourHighQuality },
		{ controls::draft::NoiseReductionModeMinimal, RPiController::DenoiseMode::ColourOff },
		{ controls::draft::NoiseReductionModeZSL, RPiController::DenoiseMode::ColourHighQuality },
	};

	for (auto const &ctrl : controls) {
		switch (ctrl.first) {
		case controls::draft::NOISE_REDUCTION_MODE: {
			nrMode_ = controls.get(controls::draft::NoiseReductionMode);

			RPiController::DenoiseAlgorithm *sdn = dynamic_cast<RPiController::DenoiseAlgorithm *>(
				controller_.getAlgorithm("SDN"));
			/* Some platforms may have a combined "denoise" algorithm instead. */
			if (!sdn)
				sdn = dynamic_cast<RPiController::DenoiseAlgorithm *>(
					controller_.getAlgorithm("denoise"));
			if (!sdn) {
				LOG(IPARPI, Warning)
					<< "Could not set NOISE_REDUCTION_MODE - no SDN algorithm";
				break;
			}

			int32_t idx = ctrl.second.get<int32_t>();
			auto mode = DenoiseModeTable.find(idx);
			if (mode != DenoiseModeTable.end())
				sdn->setMode(mode->second);
			break;
		}

		case controls::AF_WINDOWS:
			applyAfStatsCfg(ctrls_, ctrl.second.get<Span<const Rectangle>>());
			break;
		}
	}
}

bool IpaVc4::validateIspControls()
{
	static const uint32_t ctrls[] = {
		V4L2_CID_USER_CISP_LITE_TOP,
		V4L2_CID_USER_CISP_LITE_DPC,
		V4L2_CID_USER_CISP_LITE_BLC,
		V4L2_CID_USER_CISP_LITE_BNR,
		V4L2_CID_USER_CISP_LITE_DGAIN,
		V4L2_CID_USER_CISP_LITE_LSC,
		V4L2_CID_USER_CISP_LITE_DEMOSAIC,
		V4L2_CID_USER_CISP_LITE_WB,
		V4L2_CID_USER_CISP_LITE_CCM,
		V4L2_CID_USER_CISP_LITE_GAMMA,
		V4L2_CID_USER_CISP_LITE_CSC,
		V4L2_CID_USER_CISP_LITE_YUVNR,
		V4L2_CID_USER_CISP_LITE_TDN,
		V4L2_CID_USER_CISP_LITE_EE,
		// V4L2_CID_USER_CISP_LITE_STAT_AE_CFG,
		// V4L2_CID_USER_CISP_LITE_STAT_AWB_CFG,
	};

	for (auto c : ctrls) {
		if (ispCtrls_.find(c) == ispCtrls_.end()) {
			LOG(IPARPI, Error) << "Unable to find ISP control "
					   << utils::hex(c);
			return false;
		}
	}

	return true;
}

void IpaVc4::applyAWB(const struct AwbStatus *awbStatus, ControlList &ctrls)
{
	LOG(IPARPI, Debug) << "Applying WB R: " << awbStatus->gainR << " B: "
			   << awbStatus->gainB;

	cisp_lite_wb wb;
	wb.enabled = 1;
	wb.gain[0] = awbStatus->gainR * 256 + .5;
	wb.gain[1] = awbStatus->gainG * 256 + .5;
	wb.gain[2] = awbStatus->gainB * 256 + .5;
	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&wb),
					    sizeof(wb) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_WB, c);
}

void IpaVc4::applyDG(double digitalGain,
		     const struct AwbStatus *awbStatus, ControlList &ctrls)
{
	if (awbStatus) {
		/*
		 * We must apply sufficient extra digital gain to stop any of the channel gains being
		 * less than 1, which would cause saturation artifacts. Note that one of the colour
		 * channels is still getting the minimum possible gain, so it's not a "real" gain
		 * increase.
		 */
		double minColourGain = std::min({ awbStatus->gainR, awbStatus->gainG, awbStatus->gainB, 1.0 });
		/* The 0.1 here doesn't mean much, but just stops arithmetic errors and extreme behaviour. */
		double extraGain = 1.0 / std::max({ minColourGain, 0.1 });
		digitalGain *= extraGain;
	}

	cisp_lite_dgain dgain;

	dgain.enabled = 1;
	dgain.gain = static_cast<uint16_t>(digitalGain * 256 + .5);

	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&dgain),
					    sizeof(dgain) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_DGAIN, c);
}

void IpaVc4::applyCCM(const struct CcmStatus *ccmStatus, ControlList &ctrls)
{
	cisp_lite_ccm ccm;

	for (int i = 0; i < 9; i++) {
		ccm.matrix[i] = ccmStatus->matrix[i] * 256 + .5;
	}

	ccm.enabled = 1;

	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&ccm),
					    sizeof(ccm) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_CCM, c);
}

void IpaVc4::applyBlackLevel(const struct BlackLevelStatus *blackLevelStatus, ControlList &ctrls)
{
	cisp_lite_blc blackLevel;

	blackLevel.enabled = 1;
	blackLevel.black_val[0] = blackLevelStatus->blackLevelR * 4096 / 65536;
	blackLevel.black_val[1] = blackLevelStatus->blackLevelG * 4096 / 65536;
	blackLevel.black_val[2] = blackLevelStatus->blackLevelG * 4096 / 65536;
	blackLevel.black_val[3] = blackLevelStatus->blackLevelB * 4096 / 65536;
	blackLevel.mul_coeff[0] = 0x100;
	blackLevel.mul_coeff[1] = 0x100;
	blackLevel.mul_coeff[2] = 0x100;
	blackLevel.mul_coeff[3] = 0x100;

	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&blackLevel),
					    sizeof(blackLevel) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_BLC, c);
}

void IpaVc4::applyGamma(const struct ContrastStatus *contrastStatus, ControlList &ctrls)
{
	struct cisp_lite_gamma gamma;

	gamma.enabled = 1;

	for (unsigned int i = 0; i < 256; i++) {
		uint16_t x = i * 65536 / 256;
		uint16_t y = contrastStatus->gammaCurve.eval(x);
		// LOG(IPARPI, Debug) << "Gamma x " << x << " y " << y;
		gamma.lut_table[i+256*0] = y * 256 / 65536; //R lut
		gamma.lut_table[i+256*1] = y * 256 / 65536; //G lut
		gamma.lut_table[i+256*2] = y * 256 / 65536; //B lut
	}

	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&gamma),
					    sizeof(gamma) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_GAMMA, c);
}

void IpaVc4::applyGEQ(const struct GeqStatus * /*geqStatus*/, ControlList & /*ctrls*/)
{
}

/*
 * Bilateral LUTs, same construction as Vitis bnr_gen_lut_table / ynr_gen_lut_table.
 * Weight is U5: round(31 * exp(-d² / (2σ²))). BNR samples a 9×9 kernel at even
 * sites (5×5) and odd sites (4×4). YNR is a dense 7×7, and its range table stops
 * at d < 32; the rest stays 0.
 */
static int _bilateralWeight(double dist2, double sigma, int wmax)
{
	double g = std::exp(-dist2 / (2.0 * sigma * sigma));
	int w = static_cast<int>(std::round(wmax * g));

	return std::clamp(w, 0, wmax);
}

static void bnrGenLut(uint8_t spaceKernel1[5 * 5], uint8_t spaceKernel2[4 * 4],
			  uint8_t colorWeight[256], float sigmaS, float sigmaR)
{
	constexpr int wmax = (1 << 5) - 1;
	uint8_t k9[9 * 9];
	constexpr int r = 9 / 2;

	for (int i = 0; i < 9; i++) {
		for (int j = 0; j < 9; j++) {
			int di = i - r;
			int dj = j - r;
			k9[i * 9 + j] = _bilateralWeight(di * di + dj * dj, sigmaS, wmax);
		}
	}
	for (int i = 0; i < 5; i++) {
		for (int j = 0; j < 5; j++)
			spaceKernel1[i * 5 + j] = k9[(i * 2) * 9 + (j * 2)];
	}
	for (int i = 0; i < 4; i++) {
		for (int j = 0; j < 4; j++)
			spaceKernel2[i * 4 + j] = k9[(i * 2 + 1) * 9 + (j * 2 + 1)];
	}
	for (int d = 0; d < 256; d++) {
		int w = _bilateralWeight(d * d, sigmaR, wmax);
		if (d > 0 && w > colorWeight[d - 1])
			w = colorWeight[d - 1];
		colorWeight[d] = w;
	}
}

static void ynrGenLut(uint8_t spaceKernel[7 * 7], uint8_t colorWeight[256],
			  float sigmaS, float sigmaR)
{
	constexpr int wmax = (1 << 5) - 1;

	for (int i = 0; i < 7; i++) {
		for (int j = 0; j < 7; j++) {
			int di = i - 3;
			int dj = j - 3;
			spaceKernel[i * 7 + j] = _bilateralWeight(di * di + dj * dj, sigmaS, wmax);
		}
	}
	for (int d = 0; d < (1 << 5); d++) {
		int w = _bilateralWeight(d * d, sigmaR, wmax);
		if (d > 0 && w > colorWeight[d - 1])
			w = colorWeight[d - 1];
		colorWeight[d] = w;
	}
}

static void tdnGenAlphaLut(unsigned still_floor, unsigned motion_clip, uint8_t lut[256])
{
	for (int d = 0; d < 256; d++) {
		if (static_cast<unsigned>(d) >= motion_clip)
			lut[d] = 255;
		else
			lut[d] = still_floor + (255 - still_floor) * d / motion_clip;
	}
}

void IpaVc4::applyDenoise([[maybe_unused]] const struct DenoiseStatus *denoiseStatus,
			  ControlList &ctrls, bool consumeTdnReset)
{
	/* HDR and DRC stay at the driver default, which is disabled. */
	const int32_t mode = nrMode_.value_or(-1);
	const bool bnrOn = mode == controls::draft::NoiseReductionModeMinimal ||
			   mode == controls::draft::NoiseReductionModeFast ||
			   mode == controls::draft::NoiseReductionModeHighQuality ||
			   mode == controls::draft::NoiseReductionModeZSL;
	const bool ynrOn = mode == controls::draft::NoiseReductionModeFast ||
			   mode == controls::draft::NoiseReductionModeHighQuality ||
			   mode == controls::draft::NoiseReductionModeZSL;
	const uint8_t cnrLevel = (mode == controls::draft::NoiseReductionModeHighQuality ||
				  mode == controls::draft::NoiseReductionModeZSL) ? 4 :
				 mode == controls::draft::NoiseReductionModeFast ? 2 : 0;
	/* Same σ as Vitis isp_pipe.c bnr_sigma_* / ynr_sigma_*. */
	constexpr float sigmaS = 3.0f;
	constexpr float sigmaR = 8.0f;

	struct cisp_lite_bnr bnr = {};
	bnr.enabled = bnrOn ? 1u : 0u;
	bnrGenLut(bnr.spatial_weight_kernel_1, bnr.spatial_weight_kernel_2, bnr.range_weight_table,
		      sigmaS, sigmaR);
	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&bnr),
					    sizeof(bnr) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_BNR, c);

	struct cisp_lite_yuvnr yuvnr = {};
	ynrGenLut(yuvnr.spatial_weight_kernel, yuvnr.range_weight_table, sigmaS, sigmaR);
	yuvnr.enabled = ynrOn ? 1u : 0u;
	yuvnr.cnr_nr_level = cnrLevel;
	ControlValue c2(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&yuvnr),
					    sizeof(yuvnr) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_YUVNR, c2);

	struct cisp_lite_tdn tdn = {};
	tdn.enabled = tdnActive_ ? 1 : 0;
	tdn.sad3 = 1;
	tdn.sad_shift = 3;
	tdn.chroma = 1;
	if (tdnActive_ && tdnReset_)
		tdnGenAlphaLut(255, 0, tdn.alpha_lut);
	else
		tdnGenAlphaLut(32, 24, tdn.alpha_lut);
	if (consumeTdnReset && tdnActive_ && tdnReset_)
		tdnReset_ = false;
	ControlValue c3(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&tdn),
					     sizeof(tdn) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_TDN, c3);

	LOG(IPARPI, Debug) << "Denoise nr " << mode
			   << " bnr " << bnr.enabled
			   << " yuvnr " << yuvnr.enabled
			   << " cnr " << static_cast<int>(yuvnr.cnr_nr_level)
			   << " tdn " << tdn.enabled;
}

void IpaVc4::applySharpen(const struct SharpenStatus *sharpenStatus, ControlList &ctrls)
{
	cisp_lite_ee ee;
	ee.enabled = sharpenStatus->strength >= 0.5;
	ee.strength = 16 + 16 * sharpenStatus->strength;//FIXME
	LOG(IPARPI, Debug) << "Sharpen strength " << sharpenStatus->strength;

	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&ee),
					    sizeof(ee) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_EE, c);
}

void IpaVc4::applyDPC(const struct DpcStatus *dpcStatus, ControlList &ctrls)
{
	cisp_lite_dpc dpc;

	if (dpcStatus->strength == 0) {
		dpc.enabled = 0;
		dpc.threshold = 0;
	} else if (dpcStatus->strength == 1) {
		dpc.enabled = 1;
		dpc.threshold = 0x40;
	} else {
		dpc.enabled = 1;
		dpc.threshold = 0x4;
	}

	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&dpc),
					    sizeof(dpc) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_DPC, c);
}

static float get_best_mul_rshift(float radio, int max_rshift, int &mul, int &rshift)
{
    int best_rshift = 1;
    int best_mul = radio * (1 << best_rshift) + 0.5;
    float min_diff = fabs(float(best_mul) / (1 << best_rshift) - radio);
    for (int i = 2; i <= max_rshift; i++) {
        int tmp_rshift = i;
        int tmp_mul = radio * (1 << tmp_rshift) + 0.5;
        float diff = fabs(float(tmp_mul) / (1 << tmp_rshift) - radio);
        if (diff < min_diff) {
            min_diff = diff;
            best_rshift = tmp_rshift;
            best_mul = tmp_mul;
        }
    }
    mul = best_mul;
    rshift = best_rshift;
    return min_diff;
}

void IpaVc4::applyLS(const struct AlscStatus *lsStatus, ControlList &ctrls)
{
#define GRID_M 16
#define GRID_N 12
	uint16_t grid_width = (mode_.width + GRID_M / 2) / GRID_M;
	uint16_t grid_height = (mode_.height + GRID_N / 2) / GRID_N;
	int best_mul, best_rshift;
	float diff;
	diff = get_best_mul_rshift(1.0 / grid_width, 16, best_mul, best_rshift);
    LOG(IPARPI, Debug) << "LSC grid_width " << grid_width << " best mul " << best_mul << " rshift " << best_rshift << " diff " << diff << std::endl;
	uint16_t grid_width_mul = best_mul;
	uint8_t  grid_width_rshift = best_rshift - 1;
	diff = get_best_mul_rshift(1.0 / grid_height, 16, best_mul, best_rshift);
    LOG(IPARPI, Debug) << "LSC grid_height " << grid_height << " best mul " << best_mul << " rshift " << best_rshift << " diff " << diff << std::endl;
	uint16_t grid_height_mul = best_mul;
	uint8_t  grid_height_rshift = best_rshift - 1;

	struct cisp_lite_lsc lsc;
	lsc.enabled = 0;//lsStatus ? 1 : 0;
	lsc.grid_width = grid_width;
	lsc.grid_height = grid_height;
	lsc.grid_width_mul = grid_width_mul;
	lsc.grid_width_rshift = grid_width_rshift;
	lsc.grid_height_mul = grid_height_mul;
	lsc.grid_height_rshift = grid_height_rshift;

	uint16_t *gain_r = &lsc.grid_gain_table[0 * GRID_M * GRID_N];
	uint16_t *gain_gr = &lsc.grid_gain_table[1 * GRID_M * GRID_N];
	uint16_t *gain_gb = &lsc.grid_gain_table[2 * GRID_M * GRID_N];
	uint16_t *gain_b = &lsc.grid_gain_table[3 * GRID_M * GRID_N];
	if (lsStatus) {
		if (GRID_M * GRID_N != lsStatus->r.size() || GRID_M * GRID_N != lsStatus->g.size() || GRID_M * GRID_N != lsStatus->b.size()) {
			LOG(IPARPI, Error) << "LSC AlscCellsX or AlscCellsY not equal to driver";
			return;
		}
		for (int i = 0; i < GRID_N * GRID_M; i++) {
			gain_r[i]  = lsStatus->r[i] * 256 + 0.5; //U4.8
			gain_gr[i] = lsStatus->g[i] * 256 + 0.5; //U4.8
			gain_gb[i] = lsStatus->g[i] * 256 + 0.5; //U4.8
			gain_b[i]  = lsStatus->b[i] * 256 + 0.5; //U4.8
		}
	}
	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&lsc),
					    sizeof(lsc) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_LSC, c);
}

void IpaVc4::applyAfStatsCfg(ControlList &ctrls, Span<const Rectangle> windows)
{
	if (ispCtrls_.find(V4L2_CID_USER_CISP_LITE_STAT_AF_CFG) == ispCtrls_.end())
		return;

	const unsigned int width = mode_.width;
	const unsigned int height = mode_.height;
	if (!width || !height)
		return;

	Rectangle roi;

	if (!windows.empty()) {
		int x0 = windows[0].x;
		int y0 = windows[0].y;
		int x1 = windows[0].x + static_cast<int>(windows[0].width);
		int y1 = windows[0].y + static_cast<int>(windows[0].height);

		for (const Rectangle &w : windows) {
			x0 = std::min(x0, w.x);
			y0 = std::min(y0, w.y);
			x1 = std::max(x1, w.x + static_cast<int>(w.width));
			y1 = std::max(y1, w.y + static_cast<int>(w.height));
		}

		roi = Rectangle(x0, y0,
				static_cast<unsigned int>(std::max(0, x1 - x0)),
				static_cast<unsigned int>(std::max(0, y1 - y0)));
		roi = roi.boundedTo(Rectangle(0, 0, width, height));
	}

	if (roi.isNull()) {
		/* Match rpi.af default: middle 1/2 width, middle 1/3 height. */
		roi.x = static_cast<int>(width / 4);
		roi.y = static_cast<int>(height / 3);
		roi.width = width / 2;
		roi.height = height / 3;
	}

	struct cisp_lite_stat_af_cfg afCfg = {};
	afCfg.enabled = 1;
	afCfg.threshold = 0;
	afCfg.rect[0] = roi.x;
	afCfg.rect[1] = roi.y;
	afCfg.rect[2] = roi.width;
	afCfg.rect[3] = roi.height;

	ControlValue c(Span<const uint8_t>{
		reinterpret_cast<uint8_t *>(&afCfg), sizeof(afCfg) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_STAT_AF_CFG, c);

	LOG(IPARPI, Debug) << "AF stats ROI [" << roi.x << "," << roi.y
			   << "," << roi.width << "x" << roi.height << "]";
}

void IpaVc4::applyAF(const struct AfStatus *afStatus, ControlList &lensCtrls)
{
	if (!afStatus->lensSetting)
		return;

	int32_t hwpos = afStatus->lensSetting.value();
	lensCtrls.set(V4L2_CID_FOCUS_ABSOLUTE, hwpos);
	LOG(IPARPI, Debug) << "AF focus_pos " << hwpos;
}

#if 0
/*
 * Resamples a 16x12 table with central sampling to destW x destH with corner
 * sampling.
 */
void IpaVc4::resampleTable(uint16_t dest[], const std::vector<double> &src,
			   int destW, int destH)
{
	/*
	 * Precalculate and cache the x sampling locations and phases to
	 * save recomputing them on every row.
	 */
	assert(destW > 1 && destH > 1 && destW <= 64);
	int xLo[64], xHi[64];
	double xf[64];
	double x = -0.5, xInc = 16.0 / (destW - 1);
	for (int i = 0; i < destW; i++, x += xInc) {
		xLo[i] = floor(x);
		xf[i] = x - xLo[i];
		xHi[i] = xLo[i] < 15 ? xLo[i] + 1 : 15;
		xLo[i] = xLo[i] > 0 ? xLo[i] : 0;
	}

	/* Now march over the output table generating the new values. */
	double y = -0.5, yInc = 12.0 / (destH - 1);
	for (int j = 0; j < destH; j++, y += yInc) {
		int yLo = floor(y);
		double yf = y - yLo;
		int yHi = yLo < 11 ? yLo + 1 : 11;
		yLo = yLo > 0 ? yLo : 0;
		double const *rowAbove = src.data() + yLo * 16;
		double const *rowBelow = src.data() + yHi * 16;
		for (int i = 0; i < destW; i++) {
			double above = rowAbove[xLo[i]] * (1 - xf[i]) + rowAbove[xHi[i]] * xf[i];
			double below = rowBelow[xLo[i]] * (1 - xf[i]) + rowBelow[xHi[i]] * xf[i];
			int result = floor(1024 * (above * (1 - yf) + below * yf) + .5);
			*(dest++) = result > 16383 ? 16383 : result; /* want u4.10 */
		}
	}
}
#endif

} /* namespace ipa::RPi */

/*
 * External IPA module interface
 */
extern "C" {
const struct IPAModuleInfo ipaModuleInfo = {
	IPA_MODULE_API_VERSION,
	1,
	"rpi/vc4",
	"rpi/vc4",
};

IPAInterface *ipaCreate()
{
	return new ipa::RPi::IpaVc4();
}

} /* extern "C" */

} /* namespace libcamera */
