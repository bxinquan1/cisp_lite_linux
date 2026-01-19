/* SPDX-License-Identifier: ((GPL-2.0+ WITH Linux-syscall-note) OR BSD-3-Clause) */
/*
 * cisp-lite.h
 *
 * CISP Lite driver - user space header file.
 *
 * Copyright © 2022- bxinquan Ltd.
 *
 * Author: Xinquan Bian (544177215@qq.com)
 *
 */

#ifndef __CISP_LITE_H_
#define __CISP_LITE_H_

#include <linux/v4l2-controls.h>

#define V4L2_CID_USER_CISP_LITE_BASE            (V4L2_CID_USER_BASE + 0x10e0)

#define V4L2_CID_USER_CISP_LITE_TRIGGER         (V4L2_CID_USER_CISP_LITE_BASE + 0x0001)

#define V4L2_CID_USER_CISP_LITE_TOP             (V4L2_CID_USER_CISP_LITE_BASE + 0x0002)
#define V4L2_CID_USER_CISP_LITE_DPC             (V4L2_CID_USER_CISP_LITE_BASE + 0x0003)
#define V4L2_CID_USER_CISP_LITE_BLC             (V4L2_CID_USER_CISP_LITE_BASE + 0x0004)
#define V4L2_CID_USER_CISP_LITE_BNR             (V4L2_CID_USER_CISP_LITE_BASE + 0x0005)
#define V4L2_CID_USER_CISP_LITE_DGAIN           (V4L2_CID_USER_CISP_LITE_BASE + 0x0006)
#define V4L2_CID_USER_CISP_LITE_LSC             (V4L2_CID_USER_CISP_LITE_BASE + 0x0007)
#define V4L2_CID_USER_CISP_LITE_DEMOSAIC        (V4L2_CID_USER_CISP_LITE_BASE + 0x0008)
#define V4L2_CID_USER_CISP_LITE_WB              (V4L2_CID_USER_CISP_LITE_BASE + 0x0009)
#define V4L2_CID_USER_CISP_LITE_CCM             (V4L2_CID_USER_CISP_LITE_BASE + 0x000a)
#define V4L2_CID_USER_CISP_LITE_GAMMA           (V4L2_CID_USER_CISP_LITE_BASE + 0x000b)
#define V4L2_CID_USER_CISP_LITE_CSC             (V4L2_CID_USER_CISP_LITE_BASE + 0x000c)
#define V4L2_CID_USER_CISP_LITE_YUVNR           (V4L2_CID_USER_CISP_LITE_BASE + 0x000d)
#define V4L2_CID_USER_CISP_LITE_EE              (V4L2_CID_USER_CISP_LITE_BASE + 0x000e)
#define V4L2_CID_USER_CISP_LITE_STAT_AE_CFG     (V4L2_CID_USER_CISP_LITE_BASE + 0x000f)
#define V4L2_CID_USER_CISP_LITE_STAT_AWB_CFG    (V4L2_CID_USER_CISP_LITE_BASE + 0x0010)

/*
 * CISP-LITE IP Modules
 *    |----------------- RAW -----------------|  |------------ RGB -----------| |------ YUV ------|  |---------------- CHN ----------------| 
    -> DPC -> BLC -> BNR -> DGAIN -> LSC -> DEMOSAIC -> WB -> CCM -> GAMMA -> CSC -> YNR/CNR -> EE -> YUV2RGB -> CROP -> DSCALE -> 444TO422 ->
                                         |           |                                             |
                                         v           v                                             |
                                       STAT_AE   STAT_AWB                                          -> YUV2RGB -> CROP -> DSCALE -> 444TO422 ->
 * */



// HW trigger
struct cisp_lite_trigger {
    __u32 auto_start;  // frame start on ap_done interrupt
    __u32 force_start; // Manual force frame start
};

/* ISP Configure structure define */

// TOP enable
struct cisp_lite_top {
    __u32 dpc_en        :1;
    __u32 blc_en        :1;
    __u32 bnr_en        :1;
    __u32 dgain_en      :1;
    __u32 lsc_en        :1;
    __u32 demosaic_en   :1;
    __u32 wb_en         :1;
    __u32 ccm_en        :1;
    __u32 gamma_en      :1;
    __u32 csc_en        :1;
    __u32 yuvnr_en      :1;
    __u32 ee_en         :1;
    __u32 stat_ae_en    :1;
    __u32 stat_awb_en   :1;
};

// DPC - Defective Pixel Correction
struct cisp_lite_dpc {
    __u32 enabled;
    __u16 threshold; //U12
};

// BLC - Black Level Correction
struct cisp_lite_blc {
    __u32 enabled;
    __u16 black_val[4]; //R,Gr,Gb,B U12
    __u16 mul_coeff[4]; //R,Gr,Gb,B U4.8
};

// BNR - Bayer Noise Reduction
struct cisp_lite_bnr {
    __u32 enabled;
    __u8  space_kernel_1[3*3]; //U5
    __u8  space_kernel_2[2*2]; //U5
    __u16 color_curve_x[9];    //U12
    __u8  color_curve_y[9];    //U5
};

// DGAIN - Digital Gain
struct cisp_lite_dgain {
    __u32 enabled;
    __u16 gain;  //U4.8
};

// LSC - Lens Shading Correction
// Mesh grid 16 x 12
struct cisp_lite_lsc {
    __u32 enabled;
    __u16 grid_width;
    __u16 grid_height;
    __u16 grid_width_mul;     /*diffX / grid_width = (diffX * grid_width_mul) >> (grid_width_rshift + 1)*/
    __u8  grid_width_rshift;
    __u16 grid_height_mul;    /*diffY / grid_height = (diffY * grid_height_mul) >> (grid_height_rshift + 1)*/
    __u8  grid_height_rshift;
    __u16 grid_gain_table[16 * 12 * 4]; //U4.8 16x12 gain table for R,Gr,Gb,B
};

// Demosaic - Bayer to RGB
struct cisp_lite_demosaic {
    __u32 enabled;
};

// WB - White Balance
struct cisp_lite_wb {
    __u32 enabled;
    __u16 gain[3]; //R,G,B gain U4.8
};

// CCM - Color Correction Matrix
struct cisp_lite_ccm {
    __u32 enabled;
    __s16 matrix[3*3]; //S3.8
    __s16 offset[3];   //S12
};

// Gamma - Gamma Correction
struct cisp_lite_gamma {
    __u32 enabled;
    __u8  lut_table[256 * 3]; //R,G,B lut_table
};

// CSC - Color Space Conversion (RGB to YUV)
struct cisp_lite_csc {
    __u32 enabled;
};

// YUVNR - Y/UV Noise Reduction
struct cisp_lite_yuvnr {
    __u32 enabled;
    __u8  space_kernel[7*7]; //U5
    __u16 color_curve_x[9];  //U12
    __u8  color_curve_y[9];  //U5
    __u8  cnr_nr_level;      //0~4
};

// EE - Edge Enhancement
struct cisp_lite_ee {
    __u32 enabled;
    __u8  strength; //U4.4 normal-1.0
};

// AE_CFG - Configure to Auto Exposure Statistics
struct cisp_lite_stat_ae_cfg {
    __u32 enabled;
    __u16 rect[4]; //x,y,w,h
};

// AWB_CFG - Configure to Auto White Balance Statistics
struct cisp_lite_stat_awb_cfg {
    __u32 enabled;
    __u16 rect[4]; //x,y,w,h
    __u16 min_val[3]; //R,G,B min
    __u16 max_val[3]; //R,G,B max
};


/* ISP statistics buffer define */

#define V4L2_META_FMT_CISP_LITE_STAT        v4l2_fourcc('C', 'I', 'S', 'P') 
#define CISP_LITE_AE_HIST_BIN_NUM           (256)

// AE stats result
struct cisp_lite_stat_ae_result {
    __u64 cnt[4]; //R,Gr,Gb,B
    __u64 sum[4]; //R,Gr,Gb,B
    __u64 hist[CISP_LITE_AE_HIST_BIN_NUM * 4]; //R,Gr,Gb,B
};

// AWB stats result
struct cisp_lite_stat_awb_result {
    __u64 cnt[3]; //R,G,B
    __u64 sum[3]; //R,G,B
};

// ALL stats result
struct cisp_lite_stat_result {
    struct cisp_lite_stat_ae_result  ae;
    struct cisp_lite_stat_awb_result awb;
};

#endif /* __CISP_LITE_H_ */
