/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (C) 2019, Raspberry Pi Ltd
 *
 * camera information for ar1335 sensor
 */

#include <assert.h>

#include "cam_helper.h"

using namespace RPiController;

class CamHelperAr1335 : public CamHelper
{
public:
	CamHelperAr1335();
	uint32_t gainCode(double gain) const override;
	double gain(uint32_t gainCode) const override;
	unsigned int hideFramesStartup() const override;
	unsigned int hideFramesModeSwitch() const override;
	unsigned int mistrustFramesStartup() const override;
	unsigned int mistrustFramesModeSwitch() const override;

private:
	/*
	 * Smallest difference between the frame length and integration time,
	 * in units of lines.
	 */
	static constexpr int frameIntegrationDiff = 4;
};

/*
 * OV5647 doesn't output metadata, so we have to use the "unicam parser" which
 * works by counting frames.
 */

CamHelperAr1335::CamHelperAr1335()
	: CamHelper({}, frameIntegrationDiff)
{
}

static double calc_gain(uint16_t dg, uint16_t cg, uint16_t fg)
{
    double digital = dg / 64.0;
    double coarse  = (cg == 0) ? 0.5 : (1u << (cg - 1));
    double fine    = (fg + 16) / 16.0;
    return fine * coarse * digital;
}

double CamHelperAr1335::gain(uint32_t code) const
{
	uint16_t fg = (code >> 0) & 0xf;
	uint16_t cg = (code >> 4) & 0x7;
	uint16_t dg = (code >> 7) & 0x1ff;
	return calc_gain(dg, cg, fg);
}

//0.5x ~ 61.88x
uint32_t CamHelperAr1335::gainCode(double gain) const
{
    if (gain <= 0.0) gain = 1e-3;
    for (uint16_t dg = 0x40; dg <= 511; ++dg) {
        for (uint16_t cg = 0; cg <= 3; ++cg) {
            for (uint16_t fg = 0; fg <= 15; ++fg) {
                if (calc_gain(dg, cg, fg) >= gain)
                    return (dg << 7) | (cg << 4) | fg;
            }
        }
    }
    return (511 << 7) | (3 << 4) | 15;
}

unsigned int CamHelperAr1335::hideFramesStartup() const
{
	/*
	 * On startup, we get a couple of under-exposed frames which
	 * we don't want shown.
	 */
	return 2;
}

unsigned int CamHelperAr1335::hideFramesModeSwitch() const
{
	/*
	 * After a mode switch, we get a couple of under-exposed frames which
	 * we don't want shown.
	 */
	return 2;
}

unsigned int CamHelperAr1335::mistrustFramesStartup() const
{
	/*
	 * First couple of frames are under-exposed and are no good for control
	 * algos.
	 */
	return 2;
}

unsigned int CamHelperAr1335::mistrustFramesModeSwitch() const
{
	/*
	 * First couple of frames are under-exposed even after a simple
	 * mode switch, and are no good for control algos.
	 */
	return 2;
}

static CamHelper *create()
{
	return new CamHelperAr1335();
}

static RegisterCamHelper reg("ar1335", &create);
