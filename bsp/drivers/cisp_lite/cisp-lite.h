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
#define V4L2_CID_USER_CISP_LITE_DPC_S           (V4L2_CID_USER_CISP_LITE_BASE + 0x0004)
#define V4L2_CID_USER_CISP_LITE_BLC             (V4L2_CID_USER_CISP_LITE_BASE + 0x0005)
#define V4L2_CID_USER_CISP_LITE_BLC_S           (V4L2_CID_USER_CISP_LITE_BASE + 0x0006)
#define V4L2_CID_USER_CISP_LITE_HDR             (V4L2_CID_USER_CISP_LITE_BASE + 0x0007)
#define V4L2_CID_USER_CISP_LITE_BNR             (V4L2_CID_USER_CISP_LITE_BASE + 0x0008)
#define V4L2_CID_USER_CISP_LITE_DGAIN           (V4L2_CID_USER_CISP_LITE_BASE + 0x0009)
#define V4L2_CID_USER_CISP_LITE_LSC             (V4L2_CID_USER_CISP_LITE_BASE + 0x000a)
#define V4L2_CID_USER_CISP_LITE_DEMOSAIC        (V4L2_CID_USER_CISP_LITE_BASE + 0x000b)
#define V4L2_CID_USER_CISP_LITE_WB              (V4L2_CID_USER_CISP_LITE_BASE + 0x000c)
#define V4L2_CID_USER_CISP_LITE_CCM             (V4L2_CID_USER_CISP_LITE_BASE + 0x000d)
#define V4L2_CID_USER_CISP_LITE_DRC             (V4L2_CID_USER_CISP_LITE_BASE + 0x000e)
#define V4L2_CID_USER_CISP_LITE_GAMMA           (V4L2_CID_USER_CISP_LITE_BASE + 0x000f)
#define V4L2_CID_USER_CISP_LITE_CSC             (V4L2_CID_USER_CISP_LITE_BASE + 0x0010)
#define V4L2_CID_USER_CISP_LITE_TDN             (V4L2_CID_USER_CISP_LITE_BASE + 0x0011)
#define V4L2_CID_USER_CISP_LITE_YUVNR           (V4L2_CID_USER_CISP_LITE_BASE + 0x0012)
#define V4L2_CID_USER_CISP_LITE_EE              (V4L2_CID_USER_CISP_LITE_BASE + 0x0013)
#define V4L2_CID_USER_CISP_LITE_STAT_AE_CFG     (V4L2_CID_USER_CISP_LITE_BASE + 0x0014)
#define V4L2_CID_USER_CISP_LITE_STAT_AWB_CFG    (V4L2_CID_USER_CISP_LITE_BASE + 0x0015)
#define V4L2_CID_USER_CISP_LITE_STAT_AF_CFG     (V4L2_CID_USER_CISP_LITE_BASE + 0x0016)

/*
 * CISP-LITE IP Modules
 * |------------------------------ RAW -------------------------------|  |------------------- RGB ------------------| |-------- YUV --------|  |---------------- CHN ----------------| 
    -> DPC(S) -> BLC(S) -> -                                                                                             tdn_ref_rd
                            |                                                                                               |
                            v                                                                                               v
    -> DPC(L) -> BLC(L) -> HDR_MERGE(16b) -> BNR -> DGAIN -> LSC -> DEMOSAIC -> WB -> CCM -> DRC(16->8) -> GAMMA -> CSC -> TDN -> YNR/CNR -> EE -> YUV2RGB -> CROP -> DSCALE -> OSD -> 444TO422 ->
                        |                                                    |                                          |       |              |
                        v                                                    v                                          v       v              |
                    STAT_AE(L)                                           STAT_AWB                                   STAT_AF  tdn_ref_wr         -> YUV2RGB -> CROP -> DSCALE -> OSD -> 444TO422 ->
 * */



// HW trigger
struct cisp_lite_trigger {
    __u32 auto_start;  /* 1: ap_done 后自动启动下一帧; 0: 需手动触发 */
    __u32 force_start; /* 写 1: 立即强制启动一帧 */
};

/* ISP Configure structure define */

// TOP enable (bit0~19 对应 isp_cfg.enable)
struct cisp_lite_top {
    __u32 dpc_en        :1; /* DPC 坏点校正使能 */
    __u32 dpc_s_en      :1; /* DPC 坏点校正使能 */
    __u32 blc_en        :1; /* BLC 黑电平校正使能 */
    __u32 blc_s_en      :1; /* BLC 黑电平校正使能 */
    __u32 hdr_en        :1; /* HDR 高动态范围融合使能 */
    __u32 bnr_en        :1; /* BNR Bayer 降噪使能 */
    __u32 dgain_en      :1; /* DGAIN 数字增益使能 */
    __u32 lsc_en        :1; /* LSC 镜头阴影校正使能 */
    __u32 demosaic_en   :1; /* Demosaic Bayer->RGB 使能 */
    __u32 wb_en         :1; /* WB 白平衡增益使能 */
    __u32 ccm_en        :1; /* CCM 色彩校正矩阵使能 */
    __u32 drc_en        :1; /* DRC 动态范围压缩使能 */
    __u32 gamma_en      :1; /* Gamma 校正使能 */
    __u32 csc_en        :1; /* CSC RGB->YUV 使能 */
    __u32 tdn_en        :1; /* TDN 时域降噪使能 */
    __u32 yuvnr_en      :1; /* YNR/CNR 降噪使能 */
    __u32 ee_en         :1; /* EE 边缘增强使能 */
    __u32 stat_ae_en    :1; /* AE 统计使能 */
    __u32 stat_awb_en   :1; /* AWB 统计使能 */
    __u32 stat_af_en    :1; /* AF 统计使能 */
};

// DPC - Defective Pixel Correction
// 5x5 同色邻域 8 点相对中心同号且 |diff| 均超阈值则判坏点, 用 8 点中值替换
struct cisp_lite_dpc {
    __u32 enabled;     /* 模块使能: 0=关, 1=开 */
    __u16 threshold;   /* 坏点判定阈值, U12 */
};

// BLC - Black Level Correction
// out = (in - black_val) * mul_coeff;  mul_coeff ≈ MAX/(MAX-BLACK), U4.8 时 256=1.0
struct cisp_lite_blc {
    __u32 enabled;         /* 模块使能: 0=关, 1=开 */
    __u16 black_val[4];    /* 黑电平 [R,Gr,Gb,B], U12 */
    __u16 mul_coeff[4];    /* 归一化系数 [R,Gr,Gb,B], U4.8 (256=1.0) */
};

// HDR - Staggered HDR Merge (长/短曝 Bayer 融合, 12bit -> 16bit)
// S_lin = (S * ratio + 128) >> 8;  L<=th_lo 用长曝, L>=th_hi 用 S_lin, 中间线性过渡
// 长曝未饱和且短曝高于噪声、且 |L-S_lin|>motion_th 时判运动, 退回 S_lin
struct cisp_lite_hdr {
    __u32 enabled;     /* 模块使能: 0=关, 1=开 */
    __u16 ratio;       /* 长短曝比 tL/tS * gL/gS, U8.8 (256=1.0) */
    __u16 th_lo;       /* 软膝起点, U12: L<=th_lo 权重全给长曝 */
    __u16 th_hi;       /* 软膝终点, U12: L>=th_hi 权重全给短曝 */
    __u16 sat_th;      /* 长曝饱和门限, U12: L>=sat_th 不参与运动判定 */
    __u16 noise_th;    /* 短曝噪声门限, U12: S<=noise_th 不参与运动判定 */
    __u16 motion_th;   /* 运动门限, U16: |L-S_lin|>motion_th 时输出短曝 */
};

// BNR - Bayer Noise Reduction (简化双边滤波)
struct cisp_lite_bnr {
    __u32 enabled;             /* 模块使能: 0=关, 1=开 */
    __u8  spatial_weight_kernel_1[5*5]; /* 空域核 5x5 (全通道), U5, 行优先 */
    __u8  spatial_weight_kernel_2[4*4]; /* 空域核 4x4 (仅 Gr/Gb), U5, 行优先 */
    __u8  range_weight_table[256];   /* 值域权重, U5, 下标为 |ΔRAW| */
};

// DGAIN - Digital Gain: out = in * gain
struct cisp_lite_dgain {
    __u32 enabled; /* 模块使能: 0=关, 1=开 */
    __u16 gain;    /* 数字增益, U4.8 (256=1.0) */
};

// LSC - Lens Shading Correction, Mesh 16x12 双线性插值
// 网格除法用乘法+移位近似: diff / grid = (diff * mul) >> (rshift + 1)
struct cisp_lite_lsc {
    __u32 enabled;                      /* 模块使能: 0=关, 1=开 */
    __u16 grid_width;                   /* 单个网格宽度(像素) */
    __u16 grid_height;                  /* 单个网格高度(像素) */
    __u16 grid_width_mul;               /* 宽度倒数乘法因子 */
    __u8  grid_width_rshift;            /* 宽度倒数右移位数 */
    __u16 grid_height_mul;              /* 高度倒数乘法因子 */
    __u8  grid_height_rshift;           /* 高度倒数右移位数 */
    __u16 grid_gain_table[16 * 12 * 4]; /* 16x12x4 增益表 [R,Gr,Gb,B], U4.8 (256=1.0) */
};

// Demosaic - Bayer to RGB
struct cisp_lite_demosaic {
    __u32 enabled; /* 模块使能: 0=关, 1=开 */
};

// WB - White Balance: RGB 分别乘增益
struct cisp_lite_wb {
    __u32 enabled;  /* 模块使能: 0=关, 1=开 */
    __u16 gain[3];  /* 白平衡增益 [R,G,B], U4.8 (256=1.0) */
};

// CCM - Color Correction Matrix
// [Rout]   [Mrr, Mrg, Mrb]   [Rin]
// [Gout] = [Mgr, Mgg, Mgb] * [Gin]
// [Bout]   [Mbr, Mbg, Mbb]   [Bin]
struct cisp_lite_ccm {
    __u32 enabled;      /* 模块使能: 0=关, 1=开 */
    __s16 matrix[3*3];  /* 3x3 校正矩阵, 行优先, S3.8 (256=1.0) */
};

// DRC - Dynamic Range Compression (全局亮度 LUT, RGB 16bit -> 8bit)
// Y 高 8bit 查表、低 8bit 线性插值; 色度按 Y8/Y16 缩放以保持色差
struct cisp_lite_drc {
    __u32 enabled;        /* 模块使能: 0=关, 1=开 */
    __u8  lut_table[256]; /* 亮度压缩 LUT, U8, 下标为 16bit Y 的高 8bit */
};

// Gamma - Gamma Correction (LUT, 高 8bit 查表, 低位线性插值)
struct cisp_lite_gamma {
    __u32 enabled;            /* 模块使能: 0=关, 1=开 */
    __u8  lut_table[256 * 3]; /* Gamma LUT, [0:255]=R, [256:511]=G, [512:767]=B */
};

// CSC - Color Space Conversion (RGB to YUV)
struct cisp_lite_csc {
    __u32 enabled; /* 模块使能: 0=关, 1=开 */
};

// TDN - Temporal Denoise (YUV444 与上一帧参考按 α 混合)
// out = (α*cur + (256-α)*ref + 128) >> 8;  α 由 |ΔY| 或 3x3 SAD 查表, 输出回写为下一帧参考
struct cisp_lite_tdn {
    __u32 enabled;        /* 模块使能: 0=关, 1=开 */
    __u8  sad3;           /* 运动度量: 1=3x3 SAD, 0=仅中心像素 |Yc-Yr| */
    __u8  sad_shift;      /* SAD 右移位数, U3 (0~7), 移位后截断到 0~255 再查表 */
    __u8  chroma;         /* 1: UV 与 Y 共用同一 α; 0: UV 直通当前帧 */
    __u8  alpha_lut[256]; /* 运动量查表得 α, U8; 255 当作 256(全信当前帧), 0=全用参考帧 */
};

// YUVNR - Y 双边滤波 + UV 高斯降噪
struct cisp_lite_yuvnr {
    __u32 enabled;                   /* 模块使能: 0=关, 1=开 (YNR/CNR 共用) */
    __u8  spatial_weight_kernel[7*7];/* YNR 空域核 7x7, U5, 行优先 */
    __u8  range_weight_table[256];   /* YNR 值域权重, U5, 下标为 |ΔY| */
    __u8  cnr_nr_level;              /* CNR 强度: 0=不降噪, 1~4=高斯等级(越大越强) */
};

// EE - Edge Enhancement (Y 通道高频增强)
struct cisp_lite_ee {
    __u32 enabled;  /* 模块使能: 0=关, 1=开 */
    __u8  strength; /* 增强强度, U4.4 (16=1.0 为原图) */
};

// AE_CFG - Auto Exposure Statistics (Bayer 域, LSC 后抽头)
struct cisp_lite_stat_ae_cfg {
    __u32 enabled;  /* 统计使能: 0=关, 1=开 */
    __u16 rect[4];  /* 统计 ROI [x, y, w, h], 像素坐标 */
};

// AWB_CFG - Auto White Balance Statistics (RGB 域, Demosaic 后抽头)
// 仅统计 ROI 内且 min_val<=pixel<=max_val 的像素
struct cisp_lite_stat_awb_cfg {
    __u32 enabled;     /* 统计使能: 0=关, 1=开 */
    __u16 rect[4];     /* 统计 ROI [x, y, w, h], 像素坐标 */
    __u16 min_val[3];  /* 有效像素下限 [R,G,B], U12 */
    __u16 max_val[3];  /* 有效像素上限 [R,G,B], U12 */
};

// AF_CFG - Auto Focus Statistics (Y 域, CSC 后抽头)
// FV_H = Σ(Y(i,j)-Y(i,j-1))^2;  FV_V = Σ(Y(i,j)-Y(i-1,j))^2
struct cisp_lite_stat_af_cfg {
    __u32 enabled;    /* 统计使能: 0=关, 1=开 */
    __u16 rect[4];    /* 统计 ROI [x, y, w, h], 像素坐标 */
    __u8  threshold;  /* 噪声门限 U8: |grad| < threshold 不计入 FV/CNT */
};


/* ISP statistics buffer define */

#define V4L2_META_FMT_CISP_LITE_STAT        v4l2_fourcc('C', 'I', 'S', 'P') 
#define CISP_LITE_AE_HIST_BIN_NUM           (256)

// AE stats result
struct cisp_lite_stat_ae_result {
    __u64 cnt[4];                              /* ROI 内像素个数 [R,Gr,Gb,B] */
    __u64 sum[4];                              /* ROI 内像素值和 [R,Gr,Gb,B] */
    __u64 hist[CISP_LITE_AE_HIST_BIN_NUM * 4]; /* 256bin 直方图, 通道依次 R/Gr/Gb/B */
};

// AWB stats result
struct cisp_lite_stat_awb_result {
    __u64 cnt[3]; /* 满足范围条件的像素个数 [R,G,B] */
    __u64 sum[3]; /* 满足范围条件的像素值和 [R,G,B] */
};

// AF stats result
struct cisp_lite_stat_af_result {
    __u64 fv[2];  /* 对焦评价值: [0]=FV_H 水平梯度平方和, [1]=FV_V 垂直梯度平方和 */
    __u64 cnt[2]; /* 实际计入 FV 的像素数: [0]=CNT_H, [1]=CNT_V */
};

// ALL stats result (meta 缓冲 V4L2_META_FMT_CISP_LITE_STAT)
struct cisp_lite_stat_result {
    struct cisp_lite_stat_ae_result  ae;  /* AE 统计结果 */
    struct cisp_lite_stat_awb_result awb; /* AWB 统计结果 */
    struct cisp_lite_stat_af_result  af;  /* AF 统计结果 */
};

#endif /* __CISP_LITE_H_ */
