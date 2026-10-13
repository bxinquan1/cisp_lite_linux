/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Copyright (C) 2019-2023, Raspberry Pi Ltd
 *
 * Pipeline handler for VC4-based Raspberry Pi devices
 */

#include <memory>

#include <linux/cisp-lite.h>
#include <linux/media-bus-format.h>
#include <linux/v4l2-controls.h>
#include <linux/videodev2.h>

#include <libcamera/control_ids.h>
#include <libcamera/formats.h>

#include "libcamera/internal/device_enumerator.h"
#include "libcamera/internal/dma_buf_allocator.h"

#include "../common/pipeline_base.h"
#include "../common/rpi_stream.h"

using namespace std::chrono_literals;

namespace libcamera {

LOG_DECLARE_CATEGORY(RPI)

using StreamFlag = RPi::Stream::StreamFlag;
using StreamParams = RPi::RPiCameraConfiguration::StreamParams;

namespace {

enum class Unicam : unsigned int { Image, Embedded };
enum class Isp : unsigned int { Input, Output0, Output1, Stats };

unsigned int vc4MbusFromV4L2(uint32_t fourcc)
{
	switch (fourcc) {
	case V4L2_PIX_FMT_RGB24:
	case V4L2_PIX_FMT_BGR24:
		return MEDIA_BUS_FMT_RBG888_1X24;
	case V4L2_PIX_FMT_YUYV:
	case V4L2_PIX_FMT_UYVY:
		return MEDIA_BUS_FMT_UYVY8_1X16;
	case V4L2_PIX_FMT_NV12:
	case V4L2_PIX_FMT_NV12M:
		return MEDIA_BUS_FMT_VYYUYY8_1X24;
	default:
		return 0;
	}
}

unsigned int vc4MbusFromPixel(const PixelFormat &pixelFormat)
{
	const std::vector<V4L2PixelFormat> &v4l2s =
		V4L2PixelFormat::fromPixelFormat(pixelFormat);
	if (v4l2s.empty())
		return 0;
	return vc4MbusFromV4L2(v4l2s[0].fourcc());
}

} /* namespace */

class Vc4CameraData final : public RPi::CameraData
{
public:
	Vc4CameraData(PipelineHandler *pipe)
		: RPi::CameraData(pipe)
	{
	}

	~Vc4CameraData()
	{
		freeBuffers();
	}

	V4L2VideoDevice::Formats ispFormats() const override
	{
		V4L2VideoDevice::Formats fmts;

		auto merge = [&fmts](const V4L2VideoDevice::Formats &src) {
			for (const auto &entry : src) {
				if (fmts.find(entry.first) == fmts.end())
					fmts.emplace(entry.first, entry.second);
			}
		};

		if (isp_[Isp::Output0].dev())
			merge(isp_[Isp::Output0].dev()->formats());
		if (isp_[Isp::Output1].dev())
			merge(isp_[Isp::Output1].dev()->formats());

		/*
		 * xilinx-vipp only enumerates formats for the current mbus
		 * code, so one writer may show NV12 while the other shows
		 * YUYV. Always advertise both so gst can mix 4K NV12 encode
		 * and 1080 YUYV/UYVY preview.
		 */
		std::vector<SizeRange> ranges;
		if (!fmts.empty())
			ranges = fmts.begin()->second;
		else
			ranges = { SizeRange{ Size{ 16, 16 }, Size{ 4096, 4096 }, 2, 2 } };

		const V4L2PixelFormat extras[] = {
			V4L2PixelFormat(V4L2_PIX_FMT_NV12),
			V4L2PixelFormat(V4L2_PIX_FMT_YUYV),
			V4L2PixelFormat(V4L2_PIX_FMT_UYVY),
		};
		for (V4L2PixelFormat pix : extras) {
			if (fmts.find(pix) == fmts.end())
				fmts.emplace(pix, ranges);
		}

		return fmts;
	}

	V4L2VideoDevice::Formats rawFormats() const override
	{
		return unicam_[Unicam::Image].dev()->formats();
	}

	V4L2VideoDevice *frontendDevice() override
	{
		return unicam_[Unicam::Image].dev();
	}

	V4L2Subdevice *mipirxDevice() override
	{
		return mipirx_.get();
	}

	void platformFreeBuffers() override

	{
	}

	CameraConfiguration::Status platformValidate(RPi::RPiCameraConfiguration *rpiConfig) const override;

	int platformPipelineConfigure(const std::unique_ptr<YamlObject> &root) override;

	void triggerIsp(bool b_start);
	void platformStart(const ControlList *controls) override;
	void platformStop() override;
	int setMediaLink(const char *source, unsigned int sourcePad,
			 const char *sink, unsigned int sinkPad, bool enable);
	int startTdn(Size size);
	void stopTdn();
	void tdnRdReady(FrameBuffer *buffer);
	void tdnWrReady(FrameBuffer *buffer);

	void unicamBufferDequeue(FrameBuffer *buffer);
	void ispInputDequeue(FrameBuffer *buffer);
	void ispOutputDequeue(FrameBuffer *buffer);

	void processStatsComplete(const ipa::RPi::BufferIds &buffers);
	void prepareIspComplete(const ipa::RPi::BufferIds &buffers, bool stitchSwapBuffers);
	void setIspControls(const ControlList &controls);
	void setCameraTimeout(uint32_t maxFrameLengthMs);

	/* Array of Unicam and ISP device streams and associated buffers/streams. */
	std::unique_ptr<V4L2Subdevice> mipirx_;
	std::unique_ptr<V4L2Subdevice> axis_subsetconv_;
	std::unique_ptr<V4L2Subdevice> cisp_lite_;
	std::shared_ptr<MediaDevice> ispMedia_;
	RPi::Device<Unicam, 2> unicam_;
	RPi::Device<Isp, 4> isp_;
	/* TDN reference path. Not part of streams_: only streamed while the links are on. */
	RPi::Stream tdnRd_;
	RPi::Stream tdnWr_;
	std::vector<FrameBuffer *> tdnBuffers_;
	bool tdnPrepared_ = false;
	bool tdnRunning_ = false;

	/* DMAHEAP allocation helper. */
	DmaBufAllocator dmaHeap_;
	SharedFD lsTable_;

	struct Config {
		/*
		 * The minimum number of internal buffers to be allocated for
		 * the Unicam Image stream.
		 */
		unsigned int minUnicamBuffers;
		/*
		 * The minimum total (internal + external) buffer count used for
		 * the Unicam Image stream.
		 *
		 * Note that:
		 * minTotalUnicamBuffers must be >= 1, and
		 * minTotalUnicamBuffers >= minUnicamBuffers
		 */
		unsigned int minTotalUnicamBuffers;
		/*
		 * The application will always provide a request buffer for the
		 * RAW stream, if it has been configured.
		 */
		bool rawMandatoryStream;
		/*
		 * The application will always provide a request buffer for the
		 * Output 0 stream, if it has been configured.
		 */
		bool output0MandatoryStream;
	};

	Config config_;

private:
	void platformSetIspCrop([[maybe_unused]] unsigned int index, const Rectangle &ispCrop) override
	{
		Rectangle crop = ispCrop;
		isp_[Isp::Input].dev()->setSelection(V4L2_SEL_TGT_CROP, &crop);
	}

	int platformConfigure(const RPi::RPiCameraConfiguration *rpiConfig) override;
	int platformConfigureIpa(ipa::RPi::ConfigParams &params) override;

	int platformInitIpa([[maybe_unused]] ipa::RPi::InitParams &params) override
	{
		return 0;
	}

	struct BayerFrame {
		FrameBuffer *buffer;
		ControlList controls;
		unsigned int delayContext;
	};

	void tryRunPipeline() override;
	bool findMatchingBuffers(BayerFrame &bayerFrame, FrameBuffer *&embeddedBuffer);

	std::queue<BayerFrame> bayerQueue_;
	std::queue<FrameBuffer *> embeddedQueue_;
};

class PipelineHandlerVc4 : public RPi::PipelineHandlerBase
{
public:
	PipelineHandlerVc4(CameraManager *manager)
		: RPi::PipelineHandlerBase(manager)
	{
	}

	~PipelineHandlerVc4()
	{
	}

	bool match(DeviceEnumerator *enumerator) override;

private:
	Vc4CameraData *cameraData(Camera *camera)
	{
		return static_cast<Vc4CameraData *>(camera->_d());
	}

	int prepareBuffers(Camera *camera) override;
	int platformRegister(std::unique_ptr<RPi::CameraData> &cameraData,
			     std::shared_ptr<MediaDevice> unicam,
			     std::shared_ptr<MediaDevice> isp) override;
};

bool PipelineHandlerVc4::match(DeviceEnumerator *enumerator)
{
	constexpr unsigned int numUnicamDevices = 2;

	/*
	 * Loop over all Unicam instances, but return out once a match is found.
	 * This is to ensure we correctly enumrate the camera when an instance
	 * of Unicam has registered with media controller, but has not registered
	 * device nodes due to a sensor subdevice failure.
	 */
	const char *vcap_dev[] = {"vcap_mipi_csi2_rx_ias1 output 0", "vcap_mipi_csi2_rx_rpi output 0"};
	const char *mipi_dev[] = {"a0020000.mipi_rx_to_video", "a0030000.mipi_rx_to_video"};
	for (unsigned int i = 0; i < numUnicamDevices; i++) {
		DeviceMatch unicam("xilinx-video");
		unicam.add(vcap_dev[i]);
		std::shared_ptr<MediaDevice> unicamDevice = acquireMediaDevice(enumerator, unicam);

		if (!unicamDevice) {
			LOG(RPI, Debug) << "Unable to acquire a Unicam instance";
			continue;
		}

		DeviceMatch isp("xilinx-video");
		isp.add("isp_pipe_video_dev input 0");
		std::shared_ptr<MediaDevice> ispDevice = acquireMediaDevice(enumerator, isp);

#if 1 //XXX by bxq
		static std::shared_ptr<MediaDevice> ispDev_; //XXX by bxq, all camera share one isp device
		if (ispDevice) {
			ispDev_ = ispDevice;
		} else if (ispDev_) {
			LOG(RPI, Warning) << "Unable to acquire ISP instance, using shared isp device";
			ispDevice = ispDev_;
		} else {
			LOG(RPI, Warning) << "Unable to acquire ISP instance";
			continue;
		}
#else
		if (!ispDevice) {
			LOG(RPI, Debug) << "Unable to acquire ISP instance";
			continue;
		}
#endif
		/*
		 * The loop below is used to register multiple cameras behind one or more
		 * video mux devices that are attached to a particular Unicam instance.
		 * Obviously these cameras cannot be used simultaneously.
		 */
		unsigned int numCameras = 0;
		for (MediaEntity *entity : unicamDevice->entities()) {
			if (entity->function() != MEDIA_ENT_F_CAM_SENSOR)
				continue;

			std::unique_ptr<RPi::CameraData> cameraData = std::make_unique<Vc4CameraData>(this);
			int ret = RPi::PipelineHandlerBase::registerCamera(cameraData,
									   unicamDevice, mipi_dev[i],
									   ispDevice, entity);
			if (ret)
				LOG(RPI, Error) << "Failed to register camera "
						<< entity->name() << ": " << ret;
			else
				numCameras++;
		}

		if (numCameras)
			return true;
	}

	return false;
}

int PipelineHandlerVc4::prepareBuffers(Camera *camera)
{
	Vc4CameraData *data = cameraData(camera);
	unsigned int minUnicamBuffers = data->config_.minUnicamBuffers;
	unsigned int minTotalUnicamBuffers = data->config_.minTotalUnicamBuffers;
	unsigned int numRawBuffers = 0, minIspBuffers = 1;
	int ret;

	if (data->unicam_[Unicam::Image].getFlags() & StreamFlag::External) {
		numRawBuffers = data->unicam_[Unicam::Image].getBuffers().size();
		/*
		 * If the application provides a guarantees that Unicam
		 * image buffers will always be provided for the RAW stream
		 * in a Request, we need no internal Unicam buffers.
		 */
		if (data->config_.rawMandatoryStream) {
			minUnicamBuffers = 0;
			minTotalUnicamBuffers = 0;
		}
	}

	if (data->isp_[Isp::Output0].getFlags() & StreamFlag::External) {
		/*
		 * Since the ISP runs synchronous with the IPA and requests,
		 * we only ever need a maximum of one internal buffer. Any
		 * buffers the application wants to hold onto will already
		 * be exported through PipelineHandlerRPi::exportFrameBuffers().
		 *
		 * However, as above, if the application provides a guarantee
		 * that the buffer will always be provided for the ISP Output0
		 * stream in a Request, we don't need any internal buffers
		 * allocated.
		 */
		if (data->config_.output0MandatoryStream)
			minIspBuffers = 0;
	}

	/* Decide how many internal buffers to allocate. */
	for (auto const stream : data->streams_) {
		unsigned int numBuffers;
		/*
		 * For Unicam, allocate a minimum number of buffers for internal
		 * use as we want to avoid any frame drops.
		 */
		if (stream == &data->unicam_[Unicam::Image]) {
			/*
			 * If an application has configured a RAW stream, allocate
			 * additional buffers to make up the minimum, but ensure
			 * we have at least minUnicamBuffers of internal buffers
			 * to use to minimise frame drops.
			 */
			numBuffers = std::max<int>(minUnicamBuffers,
						   minTotalUnicamBuffers - numRawBuffers);
			LOG(RPI, Debug) << "Unicam::Image numBuffers " << numBuffers;
		} else if (stream == &data->isp_[Isp::Input]) {
			/*
			 * ISP input buffers are imported from Unicam, so follow
			 * similar logic as above to count all the RAW buffers
			 * available.
			 */
			numBuffers = numRawBuffers +
				     std::max<int>(minUnicamBuffers,
						   minTotalUnicamBuffers - numRawBuffers);
			LOG(RPI, Debug) << "Isp::Input numBuffers " << numBuffers;

		} else if (stream == &data->unicam_[Unicam::Embedded]) {
			/*
			 * Embedded data buffers are (currently) for internal use, and
			 * are small enough (typically 1-2KB) that we can
			 * allocate them generously to avoid causing problems in the
			 * IPA when we cannot supply the metadata.
			 *
			 * 12 are allocated as a typical application will have 8-10
			 * input buffers, so allocating more embedded buffers than that
			 * is a sensible choice.
			 *
			 * The lifetimes of these buffers are smaller than those of the
			 * raw buffers, so allocating a fixed number will still suffice
			 * if the application requests a greater number of raw
			 * buffers, as these will be recycled quicker.
			 */
			numBuffers = 12;
		} else if (stream == &data->isp_[Isp::Output0]) {
			/* Buffer count for this is handled in the earlier loop above. */
			numBuffers = minIspBuffers;
			LOG(RPI, Debug) << "Isp::Output0 numBuffers " << numBuffers;
		} else {
			/*
			 * Same reasoning as for ISP Output 0, we only ever need
			 * a maximum of one internal buffer for Output1 (required
			 * for colour denoise) and ISP statistics.
			 */
			numBuffers = 1;
			LOG(RPI, Debug) << "Other numBuffers " << numBuffers;
		}

		LOG(RPI, Debug) << "Preparing " << numBuffers
				<< " buffers for stream " << stream->name();

		ret = stream->prepareBuffers(numBuffers);
		if (ret < 0)
			return ret;
	}

	/*
	 * Pass the stats and embedded data buffers to the IPA. No other
	 * buffers need to be passed.
	 */
	mapBuffers(camera, data->isp_[Isp::Stats].getBuffers(), RPi::MaskStats);
	if (data->sensorMetadata_)
		mapBuffers(camera, data->unicam_[Unicam::Embedded].getBuffers(),
			   RPi::MaskEmbeddedData);

	return 0;
}

int PipelineHandlerVc4::platformRegister(std::unique_ptr<RPi::CameraData> &cameraData,
					 std::shared_ptr<MediaDevice> unicam,
					 std::shared_ptr<MediaDevice> isp)
{
	Vc4CameraData *data = static_cast<Vc4CameraData *>(cameraData.get());

	if (!data->dmaHeap_.isValid())
		return -ENOMEM;

	MediaEntity *unicamImage = unicam->getEntityByName("vcap_mipi_csi2_rx_ias1 output 0");
	MediaEntity *unicamMipirx = unicam->getEntityByName("a0020000.mipi_rx_to_video");
	MediaEntity *unicamAxisConv = unicam->getEntityByName("axi:camif_ias1_axis_subsetconv");
	if (!unicamImage && !unicamMipirx && !unicamAxisConv) {
		unicamImage = unicam->getEntityByName("vcap_mipi_csi2_rx_rpi output 0");
		unicamMipirx = unicam->getEntityByName("a0030000.mipi_rx_to_video");
		unicamAxisConv = unicam->getEntityByName("axi:camif_rpi_axis_subsetconv");
	}
	MediaEntity *ispOutput0 = isp->getEntityByName("isp_pipe_video_dev input 0");
	MediaEntity *ispCapture1 = isp->getEntityByName("isp_pipe_video_dev output 2");
	MediaEntity *ispCapture2 = isp->getEntityByName("isp_pipe_video_dev output 3");
	MediaEntity *ispTdnRd = isp->getEntityByName("isp_pipe_video_dev input 4");
	MediaEntity *ispTdnWr = isp->getEntityByName("isp_pipe_video_dev output 5");
	MediaEntity *ispCapture3 = isp->getEntityByName("cisp-lite_stat");
	MediaEntity *ispCispLite = isp->getEntityByName("b0020000.cisp_lite");

	if (!unicamImage || !unicamMipirx || !ispOutput0 || !ispCapture1 || !ispCapture2 || !ispCapture3 || !unicamAxisConv || !ispCispLite)
		return -ENOENT;

	/* Locate and open the unicam video streams. */
	data->unicam_[Unicam::Image] = RPi::Stream("Unicam Image", unicamImage);
	data->mipirx_ = std::make_unique<V4L2Subdevice>(unicamMipirx);
	data->axis_subsetconv_ = std::make_unique<V4L2Subdevice>(unicamAxisConv);
	data->cisp_lite_ = std::make_unique<V4L2Subdevice>(ispCispLite);

	/* An embedded data node will not be present if the sensor does not support it. */
	MediaEntity *unicamEmbedded = unicam->getEntityByName("unicam-embedded");
	if (unicamEmbedded) {
		data->unicam_[Unicam::Embedded] = RPi::Stream("Unicam Embedded", unicamEmbedded);
		data->unicam_[Unicam::Embedded].dev()->bufferReady.connect(data,
									   &Vc4CameraData::unicamBufferDequeue);
	}

	/* Tag the ISP input stream as an import stream. */
	data->isp_[Isp::Input] = RPi::Stream("ISP Input", ispOutput0, StreamFlag::ImportOnly);
	data->isp_[Isp::Output0] = RPi::Stream("ISP Output0", ispCapture1);
	data->isp_[Isp::Output1] = RPi::Stream("ISP Output1", ispCapture2);
	data->isp_[Isp::Stats] = RPi::Stream("ISP Stats", ispCapture3);
	data->ispMedia_ = isp;

	if (ispTdnRd && ispTdnWr) {
		data->tdnRd_ = RPi::Stream("ISP TDN Read", ispTdnRd,
					   StreamFlag::ImportOnly | StreamFlag::Recurrent);
		data->tdnWr_ = RPi::Stream("ISP TDN Write", ispTdnWr, StreamFlag::Recurrent);
		data->tdnRd_.dev()->bufferReady.connect(data, &Vc4CameraData::tdnRdReady);
		data->tdnWr_.dev()->bufferReady.connect(data, &Vc4CameraData::tdnWrReady);
		/*
		 * Open each node on its own. A failing read-node open must not
		 * skip the write node; startTdn() opens again if this failed.
		 */
		for (RPi::Stream *stream : { &data->tdnRd_, &data->tdnWr_ }) {
			int ret = stream->dev()->open();
			if (ret)
				LOG(RPI, Error) << "Failed to open " << stream->name()
						<< " (" << stream->dev()->deviceNode() << "): "
						<< ret;
		}
	} else {
		LOG(RPI, Warning) << "TDN video nodes not found; temporal denoise links stay unused";
	}

	/* HDR is left disabled, so the short-exposure input must not join the pipeline. */
	data->setMediaLink("isp_pipe_video_dev input 1", 0,
			   "b0020000.cisp_lite", 1, false);
	data->setMediaLink("isp_pipe_video_dev input 4", 0,
			   "b0020000.cisp_lite", 4, false);
	data->setMediaLink("b0020000.cisp_lite", 5,
			   "isp_pipe_video_dev output 5", 0, false);

	/* Wire up all the buffer connections. */
	data->unicam_[Unicam::Image].dev()->bufferReady.connect(data, &Vc4CameraData::unicamBufferDequeue);
	data->isp_[Isp::Input].dev()->bufferReady.connect(data, &Vc4CameraData::ispInputDequeue);
	data->isp_[Isp::Output0].dev()->bufferReady.connect(data, &Vc4CameraData::ispOutputDequeue);
	data->isp_[Isp::Output1].dev()->bufferReady.connect(data, &Vc4CameraData::ispOutputDequeue);
	data->isp_[Isp::Stats].dev()->bufferReady.connect(data, &Vc4CameraData::ispOutputDequeue);

	if (data->sensorMetadata_ ^ !!data->unicam_[Unicam::Embedded].dev()) {
		LOG(RPI, Warning) << "Mismatch between Unicam and CamHelper for embedded data usage!";
		data->sensorMetadata_ = false;
		if (data->unicam_[Unicam::Embedded].dev())
			data->unicam_[Unicam::Embedded].dev()->bufferReady.disconnect();
	}

	/*
	 * Open all Unicam and ISP streams. The exception is the embedded data
	 * stream, which only gets opened below if the IPA reports that the sensor
	 * supports embedded data.
	 *
	 * The below grouping is just for convenience so that we can easily
	 * iterate over all streams in one go.
	 */
	data->streams_.push_back(&data->unicam_[Unicam::Image]);
	if (data->sensorMetadata_)
		data->streams_.push_back(&data->unicam_[Unicam::Embedded]);

	for (auto &stream : data->isp_)
		data->streams_.push_back(&stream);

	{
		int ret = data->mipirx_->open();
		if (ret)
			return ret;
		ret = data->axis_subsetconv_->open();
		if (ret)
			return ret;
		ret = data->cisp_lite_->open();
		if (ret)
			return ret;

		//XXX by bxq  init convOutSubFmt
		V4L2SubdeviceFormat convOutSubFmt;
		data->axis_subsetconv_->getFormat(1, &convOutSubFmt);
		convOutSubFmt.code = data->sensorFormats_.begin()->first; //sensor first mbus format
		data->axis_subsetconv_->setFormat(1, &convOutSubFmt);
	}

	for (auto stream : data->streams_) {
		int ret = stream->dev()->open();
		if (ret)
			return ret;
	}

	if (!data->unicam_[Unicam::Image].dev()->caps().hasMediaController()) {
		LOG(RPI, Error) << "Unicam driver does not use the MediaController, please update your kernel!";
		return -EINVAL;
	}

	/* Write up all the IPA connections. */
	data->ipa_->processStatsComplete.connect(data, &Vc4CameraData::processStatsComplete);
	data->ipa_->prepareIspComplete.connect(data, &Vc4CameraData::prepareIspComplete);
	data->ipa_->setIspControls.connect(data, &Vc4CameraData::setIspControls);
	data->ipa_->setCameraTimeout.connect(data, &Vc4CameraData::setCameraTimeout);

	/*
	 * List the available streams an application may request. At present, we
	 * do not advertise Unicam Embedded and ISP Statistics streams, as there
	 * is no mechanism for the application to request non-image buffer formats.
	 */
	std::set<Stream *> streams;
	streams.insert(&data->unicam_[Unicam::Image]);
	streams.insert(&data->isp_[Isp::Output0]);
	streams.insert(&data->isp_[Isp::Output1]);

	/* Create and register the camera. */
	const std::string &id = data->sensor_->id();
	std::shared_ptr<Camera> camera =
		Camera::create(std::move(cameraData), id, streams);
	PipelineHandler::registerCamera(std::move(camera));

	LOG(RPI, Info) << "Registered camera " << id
		       << " to Unicam device " << unicam->deviceNode()
		       << " and ISP device " << isp->deviceNode();

	return 0;
}

CameraConfiguration::Status Vc4CameraData::platformValidate(RPi::RPiCameraConfiguration *rpiConfig) const
{
	std::vector<StreamParams> &rawStreams = rpiConfig->rawStreams_;
	std::vector<StreamParams> &outStreams = rpiConfig->outStreams_;

	CameraConfiguration::Status status = CameraConfiguration::Status::Valid;

	/* Can only output 1 RAW stream, or 2 YUV/RGB streams. */
	if (rawStreams.size() > 1 || outStreams.size() > 2) {
		LOG(RPI, Error) << "Invalid number of streams requested";
		return CameraConfiguration::Status::Invalid;
	}

	if (!rawStreams.empty()) {
		rawStreams[0].dev = unicam_[Unicam::Image].dev();

		/* Adjust the RAW stream to match the computed sensor format. */
		StreamConfiguration *rawStream = rawStreams[0].cfg;
		BayerFormat rawBayer = BayerFormat::fromPixelFormat(rawStream->pixelFormat);

		/* Apply the sensor bitdepth. */
		rawBayer.bitDepth = BayerFormat::fromMbusCode(rpiConfig->sensorFormat_.code).bitDepth;

		/* Default to CSI2 packing if the user request is unsupported. */
		if (rawBayer.packing != BayerFormat::Packing::CSI2 &&
		    rawBayer.packing != BayerFormat::Packing::None)
			rawBayer.packing = BayerFormat::Packing::CSI2;

		PixelFormat rawFormat = rawBayer.toPixelFormat();

		/*
		 * Try for an unpacked format if a packed one wasn't available.
		 * This catches 8 (and 16) bit formats which would otherwise
		 * fail.
		 */
		if (!rawFormat.isValid() && rawBayer.packing != BayerFormat::Packing::None) {
			rawBayer.packing = BayerFormat::Packing::None;
			rawFormat = rawBayer.toPixelFormat();
		}

		if (rawStream->pixelFormat != rawFormat ||
		    rawStream->size != rpiConfig->sensorFormat_.size) {
			rawStream->pixelFormat = rawFormat;
			rawStream->size = rpiConfig->sensorFormat_.size;

			status = CameraConfiguration::Adjusted;
		}

		rawStreams[0].format =
			RPi::PipelineHandlerBase::toV4L2DeviceFormat(unicam_[Unicam::Image].dev(), rawStream);
	}

	/* isp output must smaller than input, so first set input size to sensor's format*/
	V4L2SubdeviceFormat inPadFmt = rpiConfig->sensorFormat_;
	cisp_lite_->setFormat(0, &inPadFmt);

	/*
	 * For the two ISP outputs, one stream must be equal or smaller than the
	 * other in all dimensions.
	 *
	 * Index 0 contains the largest requested resolution.
	 */
	for (unsigned int i = 0; i < outStreams.size(); i++) {
		Size size;

		/*
		 * \todo Should we warn if upscaling, as it reduces the image
		 * quality and is usually undesired ?
		 */

		size.width = std::min(outStreams[i].cfg->size.width,
				      outStreams[0].cfg->size.width);
		size.height = std::min(outStreams[i].cfg->size.height,
				       outStreams[0].cfg->size.height);

		if (outStreams[i].cfg->size != size) {
			outStreams[i].cfg->size = size;
			status = CameraConfiguration::Status::Adjusted;
		}

		/*
		 * Output 0 must be for the largest resolution. We will
		 * have that fixed up in the code above.
		 */
		outStreams[i].dev = isp_[i == 0 ? Isp::Output0 : Isp::Output1].dev();

		/*
		 * xilinx-vipp ENUM_FMT follows the remote pad mbus code and that
		 * list is cached at open(). Set pad 2/3 first. The cached list
		 * may still omit NV12 or YUYV, so fill the fourcc directly.
		 * Pad 2 is the larger stream, pad 3 the other one.
		 */
		{
			V4L2SubdeviceFormat subFmt;
			subFmt.size = outStreams[i].cfg->size;
			subFmt.colorSpace = outStreams[i].cfg->colorSpace;
			subFmt.code = vc4MbusFromPixel(outStreams[i].cfg->pixelFormat);
			if (!subFmt.code) {
				LOG(RPI, Error) << "ISP output " << i
						<< " has no mbus code for "
						<< outStreams[i].cfg->pixelFormat;
				return CameraConfiguration::Status::Invalid;
			}

			const unsigned int pad = i == 0 ? 2 : 3;
			const V4L2SubdeviceFormat requested = subFmt;
			int ret = cisp_lite_->setFormat(pad, &subFmt);
			if (ret || subFmt.size != requested.size ||
			    subFmt.code != requested.code) {
				LOG(RPI, Error) << "cisp_lite pad " << pad
						<< " set to " << subFmt
						<< ", requested " << requested.size
						<< "-" << utils::hex(requested.code, 4);
				return CameraConfiguration::Status::Invalid;
			}

			/* One stream still programs both VIP writers. */
			if (outStreams.size() == 1) {
				V4L2SubdeviceFormat pad3 = requested;
				ret = cisp_lite_->setFormat(3, &pad3);
				if (ret || pad3.size != requested.size ||
				    pad3.code != requested.code) {
					LOG(RPI, Error) << "cisp_lite pad 3 set to "
							<< pad3 << ", requested "
							<< requested.size << "-"
							<< utils::hex(requested.code, 4);
					return CameraConfiguration::Status::Invalid;
				}
			}

			LOG(RPI, Info) << "cisp_lite pad " << pad << " " << subFmt;
		}

		outStreams[i].format = RPi::PipelineHandlerBase::toV4L2DeviceFormat(outStreams[i].dev, outStreams[i].cfg);
		if (!outStreams[i].format.fourcc.isValid()) {
			const std::vector<V4L2PixelFormat> &v4l2s =
				V4L2PixelFormat::fromPixelFormat(outStreams[i].cfg->pixelFormat);
			for (const V4L2PixelFormat &pix : v4l2s) {
				if (!vc4MbusFromV4L2(pix.fourcc()))
					continue;
				outStreams[i].format.fourcc = pix;
				break;
			}
		}
		if (!outStreams[i].format.fourcc.isValid()) {
			LOG(RPI, Error) << "ISP output " << i
					<< " not support " << outStreams[i].cfg->pixelFormat;
			return CameraConfiguration::Status::Invalid;
		}
	}

	return status;
}

int Vc4CameraData::platformPipelineConfigure(const std::unique_ptr<YamlObject> &root)
{
	config_ = {
		.minUnicamBuffers = 2,
		.minTotalUnicamBuffers = 4,
		.rawMandatoryStream = false,
		.output0MandatoryStream = false,
	};

	if (!root)
		return 0;

	std::optional<double> ver = (*root)["version"].get<double>();
	if (!ver || *ver != 1.0) {
		LOG(RPI, Error) << "Unexpected configuration file version reported";
		return -EINVAL;
	}

	std::optional<std::string> target = (*root)["target"].get<std::string>();
	if (target != "bcm2835") {
		LOG(RPI, Error) << "Unexpected target reported: expected \"bcm2835\", got "
				<< (target ? target->c_str() : "(unknown)");
		return -EINVAL;
	}

	const YamlObject &phConfig = (*root)["pipeline_handler"];
	config_.minUnicamBuffers =
		phConfig["min_unicam_buffers"].get<unsigned int>(config_.minUnicamBuffers);
	config_.minTotalUnicamBuffers =
		phConfig["min_total_unicam_buffers"].get<unsigned int>(config_.minTotalUnicamBuffers);
	config_.rawMandatoryStream =
		phConfig["raw_mandatory_stream"].get<bool>(config_.rawMandatoryStream);
	config_.output0MandatoryStream =
		phConfig["output0_mandatory_stream"].get<bool>(config_.output0MandatoryStream);

	if (config_.minTotalUnicamBuffers < config_.minUnicamBuffers) {
		LOG(RPI, Error) << "Invalid configuration: min_total_unicam_buffers must be >= min_unicam_buffers";
		return -EINVAL;
	}

	if (config_.minTotalUnicamBuffers < 1) {
		LOG(RPI, Error) << "Invalid configuration: min_total_unicam_buffers must be >= 1";
		return -EINVAL;
	}

	return 0;
}

int Vc4CameraData::platformConfigure(const RPi::RPiCameraConfiguration *rpiConfig)
{
	const std::vector<StreamParams> &rawStreams = rpiConfig->rawStreams_;
	const std::vector<StreamParams> &outStreams = rpiConfig->outStreams_;
	int ret;

	V4L2VideoDevice *unicam = unicam_[Unicam::Image].dev();
	V4L2DeviceFormat unicamFormat;

	{
		//XXX by bxq  configure subdev formats
		V4L2SubdeviceFormat snsSubFmt = rpiConfig->sensorFormat_;
		mipirx_->setFormat(0, &snsSubFmt);
		mipirx_->setFormat(1, &snsSubFmt);
		axis_subsetconv_->setFormat(0, &snsSubFmt);
		axis_subsetconv_->setFormat(1, &snsSubFmt);
		cisp_lite_->setFormat(0, &snsSubFmt); //long frame
	}
	/*
	 * See which streams are requested, and route the user
	 * StreamConfiguration appropriately.
	 */
	if (!rawStreams.empty()) {
		rawStreams[0].cfg->setStream(&unicam_[Unicam::Image]);
		unicam_[Unicam::Image].setFlags(StreamFlag::External);
		unicamFormat = rawStreams[0].format;
	} else {
		unicamFormat =
			RPi::PipelineHandlerBase::toV4L2DeviceFormat(unicam,
								     rpiConfig->sensorFormat_,
								     BayerFormat::Packing::None);
	}

	ret = unicam->setFormat(&unicamFormat);
	if (ret)
		return ret;

	ret = isp_[Isp::Input].dev()->setFormat(&unicamFormat);
	if (ret)
		return ret;

	LOG(RPI, Info) << "Sensor: " << sensor_->id()
		       << " - Selected sensor format: " << rpiConfig->sensorFormat_
		       << " - Selected unicam format: " << unicamFormat;

	/* Use a sensible small default size if no output streams are configured. */
	Size maxSize = outStreams.empty() ? Size(320, 240) : outStreams[0].cfg->size;
	V4L2DeviceFormat format;

	for (unsigned int i = 0; i < outStreams.size(); i++) {
		StreamConfiguration *cfg = outStreams[i].cfg;

		/* The largest resolution gets routed to the ISP Output 0 node. */
		RPi::Stream *stream = i == 0 ? &isp_[Isp::Output0] : &isp_[Isp::Output1];
		format = outStreams[i].format;

		if (!format.fourcc.isValid()) {
			const std::vector<V4L2PixelFormat> &v4l2s =
				V4L2PixelFormat::fromPixelFormat(cfg->pixelFormat);
			if (!v4l2s.empty())
				format.fourcc = v4l2s[0];
		}

		unsigned int mbus = vc4MbusFromV4L2(format.fourcc);
		if (!mbus) {
			LOG(RPI, Error) << "ISP " << stream->name()
					<< " not support " << format;
			return -EINVAL;
		}

		V4L2SubdeviceFormat subFmt;
		subFmt.size = format.size;
		subFmt.colorSpace = format.colorSpace;
		subFmt.code = mbus;
		const unsigned int pad = i == 0 ? 2 : 3;
		const V4L2SubdeviceFormat requested = subFmt;
		ret = cisp_lite_->setFormat(pad, &subFmt);
		if (ret || subFmt.size != requested.size ||
		    subFmt.code != requested.code) {
			LOG(RPI, Error) << "cisp_lite pad " << pad
					<< " set to " << subFmt
					<< ", requested " << requested.size;
			return -EINVAL;
		}

		LOG(RPI, Debug) << "Setting " << stream->name() << " to "
				<< format;

		ret = stream->dev()->setFormat(&format);
		if (ret)
			return -EINVAL;

		LOG(RPI, Debug)
			<< "Stream " << stream->name() << " has color space "
			<< ColorSpace::toString(cfg->colorSpace);

		cfg->setStream(stream);
		stream->setFlags(StreamFlag::External);
	}

	/*
	 * If ISP::Output0 stream has not been configured by the application,
	 * we must allow the hardware to generate an output so that the data
	 * flow in the pipeline handler remains consistent, and we still generate
	 * statistics for the IPA to use. So enable the output at a very low
	 * resolution for internal use.
	 *
	 * \todo Allow the pipeline to work correctly without Output0 and only
	 * statistics coming from the hardware.
	 */
	if (outStreams.empty()) {
		V4L2VideoDevice *dev = isp_[Isp::Output0].dev();

		format = {};
		format.size = maxSize;
		format.fourcc = dev->toV4L2PixelFormat(formats::YUV420);
		/* No one asked for output, so the color space doesn't matter. */
		format.colorSpace = ColorSpace::Sycc;
		ret = dev->setFormat(&format);
		if (ret) {
			LOG(RPI, Error)
				<< "Failed to set default format on ISP Output0: "
				<< ret;
			return -EINVAL;
		}

		LOG(RPI, Debug) << "Defaulting ISP Output0 format to "
				<< format;
	}

	/*
	 * If ISP::Output1 stream has not been requested by the application, we
	 * set it up for internal use now. This second stream will be used for
	 * fast colour denoise, and must be a quarter resolution of the ISP::Output0
	 * stream. However, also limit the maximum size to 1200 pixels in the
	 * larger dimension, just to avoid being wasteful with buffer allocations
	 * and memory bandwidth.
	 *
	 * \todo If Output 1 format is not YUV420, Output 1 ought to be disabled as
	 * colour denoise will not run.
	 */
	if (outStreams.size() <= 1) {
		V4L2VideoDevice *dev = isp_[Isp::Output1].dev();

		V4L2DeviceFormat output1Format = format; //same with output0

		/*
		 * Output1 is started even for a single stream. Its DMA crop must
		 * match pad 3, which validate may have left at the previous sink size.
		 */
		unsigned int out1Mbus = vc4MbusFromV4L2(output1Format.fourcc);
		if (out1Mbus) {
			V4L2SubdeviceFormat subFmt;
			subFmt.size = output1Format.size;
			subFmt.colorSpace = output1Format.colorSpace;
			subFmt.code = out1Mbus;
			const V4L2SubdeviceFormat requested = subFmt;
			ret = cisp_lite_->setFormat(3, &subFmt);
			if (ret || subFmt.size != requested.size ||
			    subFmt.code != requested.code) {
				LOG(RPI, Error) << "cisp_lite pad 3 set to " << subFmt
						<< ", requested " << requested.size;
				return -EINVAL;
			}
		}

		LOG(RPI, Debug) << "Setting ISP Output1 (internal) to "
				<< output1Format;

		ret = dev->setFormat(&output1Format);
		if (ret) {
			LOG(RPI, Error) << "Failed to set format on ISP Output1: "
					<< ret;
			return -EINVAL;
		}
	}

	/* ISP statistics output format. */
	format = {};
	format.fourcc = V4L2PixelFormat(V4L2_META_FMT_CISP_LITE_STAT);
	ret = isp_[Isp::Stats].dev()->setFormat(&format);
	if (ret) {
		LOG(RPI, Error) << "Failed to set format on ISP stats stream: "
				<< format;
		return ret;
	}

	/*
	 * Configure the Unicam embedded data output format only if the sensor
	 * supports it.
	 */
	if (sensorMetadata_) {
		V4L2SubdeviceFormat embeddedFormat;

		sensor_->device()->getFormat(1, &embeddedFormat);
		format = {};
		format.fourcc = V4L2PixelFormat(V4L2_META_FMT_SENSOR_DATA);
		format.planes[0].size = embeddedFormat.size.width * embeddedFormat.size.height;

		LOG(RPI, Debug) << "Setting embedded data format " << format.toString();
		ret = unicam_[Unicam::Embedded].dev()->setFormat(&format);
		if (ret) {
			LOG(RPI, Error) << "Failed to set format on Unicam embedded: "
					<< format;
			return ret;
		}
	}

	// /* Figure out the smallest selection the ISP will allow. */
	// Rectangle testCrop(0, 0, 1, 1);
	// isp_[Isp::Input].dev()->setSelection(V4L2_SEL_TGT_CROP, &testCrop);

	// /* Adjust aspect ratio by providing crops on the input image. */
	// Size size = unicamFormat.size.boundedToAspectRatio(maxSize);
	// Rectangle ispCrop = size.centeredTo(Rectangle(unicamFormat.size).center());

	// platformSetIspCrop(0, ispCrop);
	// /*
	//  * Set the scaler crop to the value we are using (scaled to native sensor
	//  * coordinates).
	//  */
	// cropParams_.emplace(std::piecewise_construct,
	// 		    std::forward_as_tuple(0),
	// 		    std::forward_as_tuple(ispCrop, testCrop.size(), 0));

	return 0;
}

int Vc4CameraData::platformConfigureIpa(ipa::RPi::ConfigParams &params)
{
	params.ispControls = isp_[Isp::Stats].dev()->controls();

	/* Allocate the lens shading table via dmaHeap and pass to the IPA. */
	if (!lsTable_.isValid()) {
		lsTable_ = SharedFD(dmaHeap_.alloc("ls_grid", ipa::RPi::MaxLsGridSize));
		if (!lsTable_.isValid())
			return -ENOMEM;

		/* Allow the IPA to mmap the LS table via the file descriptor. */
		/*
		 * \todo Investigate if mapping the lens shading table buffer
		 * could be handled with mapBuffers().
		 */
		params.lsTableHandle = lsTable_;
	}

	return 0;
}

void Vc4CameraData::triggerIsp(bool b_start)
{
	/* Manual Trigger */
	ControlList ctrls(isp_[Isp::Stats].dev()->controls());
	cisp_lite_trigger trig = {.auto_start = 0, .force_start = b_start};
	ControlValue c(Span<const uint8_t>{ reinterpret_cast<uint8_t *>(&trig), sizeof(trig) });
	ctrls.set(V4L2_CID_USER_CISP_LITE_TRIGGER, c);
	isp_[Isp::Stats].dev()->setControls(&ctrls);
}

static bool noiseModeUsesTdn(const ControlList *controls)
{
	/* auto (no mode) and every named mode except off keep the TDN links. */
	if (!controls)
		return true;

	auto mode = controls->get(controls::draft::NoiseReductionMode);
	if (!mode)
		return true;

	return *mode != controls::draft::NoiseReductionModeOff;
}

int Vc4CameraData::setMediaLink(const char *source, unsigned int sourcePad,
				const char *sink, unsigned int sinkPad, bool enable)
{
	if (!ispMedia_)
		return -ENODEV;

	MediaLink *link = ispMedia_->link(source, sourcePad, sink, sinkPad);
	if (!link) {
		LOG(RPI, Error) << "Missing media link " << source << ":" << sourcePad
				<< " -> " << sink << ":" << sinkPad;
		return -ENOENT;
	}

	int ret = link->setEnabled(enable);
	if (ret)
		LOG(RPI, Error) << "Failed to " << (enable ? "enable" : "disable")
				<< " " << source << " -> " << sink << ": " << ret;
	return ret;
}

void Vc4CameraData::tdnRdReady(FrameBuffer *buffer)
{
	/* Finished reading this reference; it can be overwritten. */
	if (tdnRunning_)
		tdnWr_.queueBuffer(buffer);
}

void Vc4CameraData::tdnWrReady(FrameBuffer *buffer)
{
	/* This is the new reference frame. */
	if (tdnRunning_)
		tdnRd_.queueBuffer(buffer);
}

int Vc4CameraData::startTdn(Size size)
{
	if (!tdnRd_.dev() || !tdnWr_.dev() || !cisp_lite_)
		return -ENODEV;

	/*
	 * setFormat() on a device that never opened ioctls fd -1 (EBADF).
	 * Registration logs an open failure and continues, so open here
	 * before touching the format.
	 */
	for (RPi::Stream *stream : { &tdnWr_, &tdnRd_ }) {
		V4L2VideoDevice *dev = stream->dev();
		if (dev->isOpen())
			continue;

		int ret = dev->open();
		if (ret) {
			LOG(RPI, Error) << "Failed to open " << stream->name()
					<< " (" << dev->deviceNode() << "): " << ret;
			return ret;
		}
	}

	V4L2SubdeviceFormat subFmt = {};
	subFmt.size = size;
	subFmt.code = MEDIA_BUS_FMT_VUY8_1X24;
	int ret = cisp_lite_->setFormat(4, &subFmt);
	if (!ret)
		ret = cisp_lite_->setFormat(5, &subFmt);
	if (ret)
		return ret;

	V4L2DeviceFormat vfmt = {};
	vfmt.size = size;
	vfmt.fourcc = V4L2PixelFormat(V4L2_PIX_FMT_VUY24);
	vfmt.colorSpace = ColorSpace::Sycc;
	vfmt.planesCount = 1;
	ret = tdnWr_.dev()->setFormat(&vfmt);
	if (!ret)
		ret = tdnRd_.dev()->setFormat(&vfmt);
	if (ret)
		return ret;

	tdnWr_.dev()->getFormat(&vfmt);
	const unsigned int bytesused = vfmt.planesCount > 0 ? vfmt.planes[0].size : 0;

	if (!tdnPrepared_) {
		ret = tdnWr_.prepareBuffers(2);
		if (ret < 0)
			return ret;
		ret = tdnRd_.prepareBuffers(2);
		if (ret < 0)
			return ret;

		tdnBuffers_.clear();
		for (const auto &buffer : tdnWr_.getBuffers())
			tdnBuffers_.push_back(buffer.second.buffer);
		if (tdnBuffers_.size() < 2)
			return -EINVAL;
		tdnPrepared_ = true;
	}

	for (FrameBuffer *buffer : tdnBuffers_) {
		if (bytesused && !buffer->_d()->metadata().planes().empty())
			buffer->_d()->metadata().planes()[0].bytesused = bytesused;
	}

	tdnRunning_ = true;
	ret = tdnRd_.queueBuffer(tdnBuffers_[0]);
	if (!ret)
		ret = tdnWr_.queueBuffer(tdnBuffers_[1]);
	if (ret) {
		tdnRunning_ = false;
		return ret;
	}

	ret = tdnRd_.dev()->streamOn();
	if (!ret)
		ret = tdnWr_.dev()->streamOn();
	if (ret) {
		tdnRunning_ = false;
		tdnRd_.dev()->streamOff();
		tdnWr_.dev()->streamOff();
	}
	return ret;
}

void Vc4CameraData::stopTdn()
{
	if (!tdnRunning_)
		return;

	tdnRunning_ = false;
	if (tdnRd_.dev())
		tdnRd_.dev()->streamOff();
	if (tdnWr_.dev())
		tdnWr_.dev()->streamOff();
}

void Vc4CameraData::platformStart(const ControlList *controls)
{
	/* HDR stays off, so the short frame must not be required to start the pipeline. */
	setMediaLink("isp_pipe_video_dev input 1", 0,
		     "b0020000.cisp_lite", 1, false);

	const bool tdn = noiseModeUsesTdn(controls);
	const int tdnIn = setMediaLink("isp_pipe_video_dev input 4", 0,
				       "b0020000.cisp_lite", 4, tdn);
	const int tdnOut = setMediaLink("b0020000.cisp_lite", 5,
					"isp_pipe_video_dev output 5", 0, tdn);
	if (!tdn || tdnIn || tdnOut) {
		stopTdn();
		if (tdn)
			LOG(RPI, Error) << "TDN requested but media links could not be enabled";
	} else {
		V4L2DeviceFormat inFmt;
		isp_[Isp::Input].dev()->getFormat(&inFmt);
		int ret = startTdn(inFmt.size);
		if (ret) {
			LOG(RPI, Error) << "Failed to start TDN reference path: " << ret;
			stopTdn();
			setMediaLink("isp_pipe_video_dev input 4", 0,
				     "b0020000.cisp_lite", 4, false);
			setMediaLink("b0020000.cisp_lite", 5,
				     "isp_pipe_video_dev output 5", 0, false);
		}
	}

	triggerIsp(false); //config manual trigger
}

void Vc4CameraData::platformStop()
{
	bayerQueue_ = {};
	embeddedQueue_ = {};
	stopTdn();
}

void Vc4CameraData::unicamBufferDequeue(FrameBuffer *buffer)
{
	RPi::Stream *stream = nullptr;
	unsigned int index;

	if (!isRunning())
		return;

	for (RPi::Stream &s : unicam_) {
		index = s.getBufferId(buffer);
		if (index) {
			stream = &s;
			break;
		}
	}

	/* The buffer must belong to one of our streams. */
	ASSERT(stream);

	LOG(RPI, Debug) << "Stream " << stream->name() << " buffer dequeue"
			<< ", buffer id " << index
			<< ", timestamp: " << buffer->metadata().timestamp;

	if (stream == &unicam_[Unicam::Image]) {
		/*
		 * Lookup the sensor controls used for this frame sequence from
		 * DelayedControl and queue them along with the frame buffer.
		 */
		auto [ctrl, delayContext] = delayedCtrls_->get(buffer->metadata().sequence);
		/*
		 * Add the frame timestamp to the ControlList for the IPA to use
		 * as it does not receive the FrameBuffer object. Also derive a
		 * corresponding wallclock value.
		 */
		wallClockRecovery_.addSample();
		uint64_t sensorTimestamp = buffer->metadata().timestamp;
		uint64_t wallClockTimestamp = wallClockRecovery_.getOutput(sensorTimestamp);

		ctrl.set(controls::SensorTimestamp, sensorTimestamp);
		ctrl.set(controls::FrameWallClock, wallClockTimestamp);
		bayerQueue_.push({ buffer, std::move(ctrl), delayContext });
		static uint64_t last_time = 0;
		static unsigned frame_cnt = 0;
		struct timespec tp;
		clock_gettime(CLOCK_MONOTONIC, &tp);
		uint64_t curr_time = (tp.tv_sec * 1000000ULL + tp.tv_nsec / 1000ULL);
		frame_cnt ++;
		if (!last_time)
			last_time = curr_time;
		if (curr_time >= last_time + 1000000LLU) {
			LOG(RPI, Warning) << "framebuf writer fps " << frame_cnt;
			last_time += 1000000LLU;
			frame_cnt = 0;
		}
	} else {
		embeddedQueue_.push(buffer);
	}

	handleState();
}

void Vc4CameraData::ispInputDequeue(FrameBuffer *buffer)
{
	if (!isRunning())
		return;

	LOG(RPI, Debug) << "Stream ISP Input buffer complete"
			<< ", buffer id " << unicam_[Unicam::Image].getBufferId(buffer)
			<< ", timestamp: " << buffer->metadata().timestamp;

	/* The ISP input buffer gets re-queued into Unicam. */
	handleStreamBuffer(buffer, &unicam_[Unicam::Image]);
	handleState();
}

void Vc4CameraData::ispOutputDequeue(FrameBuffer *buffer)
{
	RPi::Stream *stream = nullptr;
	unsigned int index = 0;

	if (!isRunning())
		return;

	for (RPi::Stream &s : isp_) {
		index = s.getBufferId(buffer);
		if (index) {
			stream = &s;
			break;
		}
	}

	/* The buffer must belong to one of our ISP output streams. */
	ASSERT(stream);

	LOG(RPI, Debug) << "Stream " << stream->name() << " buffer complete"
			<< ", buffer id " << index
			<< ", timestamp: " << buffer->metadata().timestamp;

	/*
	 * ISP statistics buffer must not be re-queued or sent back to the
	 * application until after the IPA signals so.
	 */
	if (stream == &isp_[Isp::Stats]) {
		ipa::RPi::ProcessParams params;
		params.buffers.stats = index | RPi::MaskStats;
		params.ipaContext = requestQueue_.front()->sequence();
		ipa_->processStats(params);

		static uint64_t last_time = 0;
		static unsigned frame_cnt = 0;
		struct timespec tp;
		clock_gettime(CLOCK_MONOTONIC, &tp);
		uint64_t curr_time = (tp.tv_sec * 1000000ULL + tp.tv_nsec / 1000ULL);
		frame_cnt ++;
		if (!last_time)
			last_time = curr_time;
		if (curr_time >= last_time + 1000000LLU) {
			LOG(RPI, Warning) << "cisp_lite stat fps " << frame_cnt;
			last_time += 1000000LLU;
			frame_cnt = 0;
		}
	} else {
		/* Any other ISP output can be handed back to the application now. */
		handleStreamBuffer(buffer, stream);
	}

	handleState();
}

void Vc4CameraData::processStatsComplete(const ipa::RPi::BufferIds &buffers)
{
	if (!isRunning())
		return;

	FrameBuffer *buffer = isp_[Isp::Stats].getBuffers().at(buffers.stats & RPi::MaskID).buffer;

	handleStreamBuffer(buffer, &isp_[Isp::Stats]);

	state_ = State::IpaComplete;
	handleState();
}

void Vc4CameraData::prepareIspComplete(const ipa::RPi::BufferIds &buffers,
				       [[maybe_unused]] bool stitchSwapBuffers)
{
	unsigned int embeddedId = buffers.embedded & RPi::MaskID;
	unsigned int bayer = buffers.bayer & RPi::MaskID;
	FrameBuffer *buffer;

	if (!isRunning())
		return;

	buffer = unicam_[Unicam::Image].getBuffers().at(bayer & RPi::MaskID).buffer;
	LOG(RPI, Debug) << "Input re-queue to ISP, buffer id " << (bayer & RPi::MaskID)
			<< ", timestamp: " << buffer->metadata().timestamp;

	triggerIsp(true);
	isp_[Isp::Input].queueBuffer(buffer);

	if (sensorMetadata_ && embeddedId) {
		buffer = unicam_[Unicam::Embedded].getBuffers().at(embeddedId & RPi::MaskID).buffer;
		handleStreamBuffer(buffer, &unicam_[Unicam::Embedded]);
	}

	handleState();
}

void Vc4CameraData::setIspControls(const ControlList &controls)
{
	ControlList ctrls = controls;

	isp_[Isp::Stats].dev()->setControls(&ctrls);
	handleState();
}

void Vc4CameraData::setCameraTimeout(uint32_t maxFrameLengthMs)
{
	/*
	 * Set the dequeue timeout to the larger of 5x the maximum reported
	 * frame length advertised by the IPA over a number of frames. Allow
	 * a minimum timeout value of 1s.
	 */
	utils::Duration timeout =
		std::max<utils::Duration>(1s, 5 * maxFrameLengthMs * 1ms);

	LOG(RPI, Debug) << "Setting Unicam timeout to " << timeout;
	unicam_[Unicam::Image].dev()->setDequeueTimeout(timeout);
}

void Vc4CameraData::tryRunPipeline()
{
	FrameBuffer *embeddedBuffer;
	BayerFrame bayerFrame;

	/* If any of our request or buffer queues are empty, we cannot proceed. */
	if (state_ != State::Idle || requestQueue_.empty() ||
	    bayerQueue_.empty() || (embeddedQueue_.empty() && sensorMetadata_))
		return;

	if (!findMatchingBuffers(bayerFrame, embeddedBuffer))
		return;

	/* Take the first request from the queue and action the IPA. */
	Request *request = requestQueue_.front();
	ASSERT(request->metadata().empty());

	/* See if a new ScalerCrop value needs to be applied. */
	applyScalerCrop(request->controls());

	fillRequestMetadata(bayerFrame.controls, request);

	/* Set our state to say the pipeline is active. */
	state_ = State::Busy;

	unsigned int bayer = unicam_[Unicam::Image].getBufferId(bayerFrame.buffer);

	LOG(RPI, Debug) << "Signalling prepareIsp:"
			<< " Bayer buffer id: " << bayer;

	ipa::RPi::PrepareParams params;
	params.buffers.bayer = RPi::MaskBayerData | bayer;
	params.sensorControls = std::move(bayerFrame.controls);
	params.requestControls = request->controls();
	params.ipaContext = request->sequence();
	params.delayContext = bayerFrame.delayContext;
	params.buffers.embedded = 0;

	if (embeddedBuffer) {
		unsigned int embeddedId = unicam_[Unicam::Embedded].getBufferId(embeddedBuffer);

		params.buffers.embedded = RPi::MaskEmbeddedData | embeddedId;
		LOG(RPI, Debug) << "Signalling prepareIsp:"
				<< " Embedded buffer id: " << embeddedId;
	}

	ipa_->prepareIsp(params);
}

bool Vc4CameraData::findMatchingBuffers(BayerFrame &bayerFrame, FrameBuffer *&embeddedBuffer)
{
	if (bayerQueue_.empty())
		return false;

	/*
	 * Find the embedded data buffer with a matching timestamp to pass to
	 * the IPA. Any embedded buffers with a timestamp lower than the
	 * current bayer buffer will be removed and re-queued to the driver.
	 */
	uint64_t ts = bayerQueue_.front().buffer->metadata().timestamp;
	embeddedBuffer = nullptr;
	while (!embeddedQueue_.empty()) {
		FrameBuffer *b = embeddedQueue_.front();
		if (b->metadata().timestamp < ts) {
			embeddedQueue_.pop();
			unicam_[Unicam::Embedded].returnBuffer(b);
			LOG(RPI, Debug) << "Dropping unmatched input frame in stream "
					<< unicam_[Unicam::Embedded].name();
		} else if (b->metadata().timestamp == ts) {
			/* Found a match! */
			embeddedBuffer = b;
			embeddedQueue_.pop();
			break;
		} else {
			break; /* Only higher timestamps from here. */
		}
	}

	if (!embeddedBuffer && sensorMetadata_) {
		if (embeddedQueue_.empty()) {
			/*
			 * If the embedded buffer queue is empty, wait for the next
			 * buffer to arrive - dequeue ordering may send the image
			 * buffer first.
			 */
			LOG(RPI, Debug) << "Waiting for next embedded buffer.";
			return false;
		}

		/* Log if there is no matching embedded data buffer found. */
		LOG(RPI, Debug) << "Returning bayer frame without a matching embedded buffer.";
	}

	bayerFrame = std::move(bayerQueue_.front());
	bayerQueue_.pop();

	return true;
}

REGISTER_PIPELINE_HANDLER(PipelineHandlerVc4, "rpi/vc4")

} /* namespace libcamera */
