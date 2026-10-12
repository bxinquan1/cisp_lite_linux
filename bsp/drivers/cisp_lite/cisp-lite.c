// SPDX-License-Identifier: GPL-2.0
/*
 * Driver for CISP Lite IP
 *
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/platform_device.h>
#include <linux/v4l2-subdev.h>
#include <media/media-entity.h>
#include <media/v4l2-common.h>
#include <media/v4l2-subdev.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/videobuf2-core.h>
#include <media/videobuf2-vmalloc.h>
#include <media/v4l2-ctrls.h>
#include <linux/gpio/consumer.h>
#include "cisp-lite.h"

/* from xcisp_lite_hw.h */
// CTRL
// 0x0000 : Control signals
//          bit 0  - ap_start (Read/Write/COH)
//          bit 1  - ap_done (Read/COR)
//          bit 2  - ap_idle (Read)
//          bit 3  - ap_ready (Read/COR)
//          bit 7  - auto_restart (Read/Write)
//          bit 9  - interrupt (Read)
//          others - reserved
// 0x0004 : Global Interrupt Enable Register
//          bit 0  - Global Interrupt Enable (Read/Write)
//          others - reserved
// 0x0008 : IP Interrupt Enable Register (Read/Write)
//          bit 0 - enable ap_done interrupt (Read/Write)
//          bit 1 - enable ap_ready interrupt (Read/Write)
//          others - reserved
// 0x000c : IP Interrupt Status Register (Read/COR)
//          bit 0 - ap_done (Read/COR)
//          bit 1 - ap_ready (Read/COR)
//          others - reserved
// 0x0100 ~
// 0x01ff : Memory 'bnr_range_weight_table' (256 * 5b)
//          Word n : bit [ 4: 0] - bnr_range_weight_table[4n]
//                   bit [12: 8] - bnr_range_weight_table[4n+1]
//                   bit [20:16] - bnr_range_weight_table[4n+2]
//                   bit [28:24] - bnr_range_weight_table[4n+3]
//                   others      - reserved
// 0x0200 ~
// 0x03ff : Memory 'isp_cfg' (91 * 32b)
//          Word n : bit [31:0] - isp_cfg[n]
// 0x0400 ~
// 0x04ff : Memory 'drc_lut_table' (256 * 8b)
//          Word n : bit [ 7: 0] - drc_lut_table[4n]
//                   bit [15: 8] - drc_lut_table[4n+1]
//                   bit [23:16] - drc_lut_table[4n+2]
//                   bit [31:24] - drc_lut_table[4n+3]
// 0x0500 ~
// 0x05ff : Memory 'tdn_alpha_lut' (256 * 8b)
//          Word n : bit [ 7: 0] - tdn_alpha_lut[4n]
//                   bit [15: 8] - tdn_alpha_lut[4n+1]
//                   bit [23:16] - tdn_alpha_lut[4n+2]
//                   bit [31:24] - tdn_alpha_lut[4n+3]
// 0x0600 ~
// 0x06ff : Memory 'ynr_range_weight_table' (256 * 5b)
//          Word n : bit [ 4: 0] - ynr_range_weight_table[4n]
//                   bit [12: 8] - ynr_range_weight_table[4n+1]
//                   bit [20:16] - ynr_range_weight_table[4n+2]
//                   bit [28:24] - ynr_range_weight_table[4n+3]
//                   others      - reserved
// 0x0700 ~
// 0x07ff : Memory 'stat_out' (36 * 32b)
//          Word n : bit [31:0] - stat_out[n]
// 0x0800 ~
// 0x0fff : Memory 'lsc_grid_gain_table' (768 * 12b)
//          Word n : bit [11: 0] - lsc_grid_gain_table[2n]
//                   bit [27:16] - lsc_grid_gain_table[2n+1]
//                   others      - reserved
// 0x1000 ~
// 0x13ff : Memory 'gamma_lut_table' (768 * 8b)
//          Word n : bit [ 7: 0] - gamma_lut_table[4n]
//                   bit [15: 8] - gamma_lut_table[4n+1]
//                   bit [23:16] - gamma_lut_table[4n+2]
//                   bit [31:24] - gamma_lut_table[4n+3]
// 0x1800 ~
// 0x1fff : Memory 'osd_ram' (2048 * 8b)
//          Word n : bit [ 7: 0] - osd_ram[4n]
//                   bit [15: 8] - osd_ram[4n+1]
//                   bit [23:16] - osd_ram[4n+2]
//                   bit [31:24] - osd_ram[4n+3]
// 0x2000 ~
// 0x3fff : Memory 'stat_ae_out_hist' (1024 * 36b)
//          Word 2n   : bit [31:0] - stat_ae_out_hist[n][31: 0]
//          Word 2n+1 : bit [ 3:0] - stat_ae_out_hist[n][35:32]
//                      others     - reserved
// 0x4000 ~
// 0x47ff : Memory 'osd_ram_1' (2048 * 8b)
//          Word n : bit [ 7: 0] - osd_ram_1[4n]
//                   bit [15: 8] - osd_ram_1[4n+1]
//                   bit [23:16] - osd_ram_1[4n+2]
//                   bit [31:24] - osd_ram_1[4n+3]
// (SC = Self Clear, COR = Clear on Read, TOW = Toggle on Write, COH = Clear on Handshake)

#define XCISP_LITE_CTRL_ADDR_AP_CTRL                     0x0000
#define XCISP_LITE_CTRL_ADDR_GIE                         0x0004
#define XCISP_LITE_CTRL_ADDR_IER                         0x0008
#define XCISP_LITE_CTRL_ADDR_ISR                         0x000c
#define XCISP_LITE_CTRL_ADDR_BNR_RANGE_WEIGHT_TABLE_BASE 0x0100
#define XCISP_LITE_CTRL_ADDR_BNR_RANGE_WEIGHT_TABLE_HIGH 0x01ff
#define XCISP_LITE_CTRL_WIDTH_BNR_RANGE_WEIGHT_TABLE     5
#define XCISP_LITE_CTRL_DEPTH_BNR_RANGE_WEIGHT_TABLE     256
#define XCISP_LITE_CTRL_ADDR_ISP_CFG_BASE                0x0200
#define XCISP_LITE_CTRL_ADDR_ISP_CFG_HIGH                0x03ff
#define XCISP_LITE_CTRL_WIDTH_ISP_CFG                    32
#define XCISP_LITE_CTRL_DEPTH_ISP_CFG                    91
#define XCISP_LITE_CTRL_ADDR_DRC_LUT_TABLE_BASE          0x0400
#define XCISP_LITE_CTRL_ADDR_DRC_LUT_TABLE_HIGH          0x04ff
#define XCISP_LITE_CTRL_WIDTH_DRC_LUT_TABLE              8
#define XCISP_LITE_CTRL_DEPTH_DRC_LUT_TABLE              256
#define XCISP_LITE_CTRL_ADDR_TDN_ALPHA_LUT_BASE          0x0500
#define XCISP_LITE_CTRL_ADDR_TDN_ALPHA_LUT_HIGH          0x05ff
#define XCISP_LITE_CTRL_WIDTH_TDN_ALPHA_LUT              8
#define XCISP_LITE_CTRL_DEPTH_TDN_ALPHA_LUT              256
#define XCISP_LITE_CTRL_ADDR_YNR_RANGE_WEIGHT_TABLE_BASE 0x0600
#define XCISP_LITE_CTRL_ADDR_YNR_RANGE_WEIGHT_TABLE_HIGH 0x06ff
#define XCISP_LITE_CTRL_WIDTH_YNR_RANGE_WEIGHT_TABLE     5
#define XCISP_LITE_CTRL_DEPTH_YNR_RANGE_WEIGHT_TABLE     256
#define XCISP_LITE_CTRL_ADDR_STAT_OUT_BASE               0x0700
#define XCISP_LITE_CTRL_ADDR_STAT_OUT_HIGH               0x07ff
#define XCISP_LITE_CTRL_WIDTH_STAT_OUT                   32
#define XCISP_LITE_CTRL_DEPTH_STAT_OUT                   36
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_BASE    0x0800
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_HIGH    0x0fff
#define XCISP_LITE_CTRL_WIDTH_LSC_GRID_GAIN_TABLE        12
#define XCISP_LITE_CTRL_DEPTH_LSC_GRID_GAIN_TABLE        768
#define XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_BASE        0x1000
#define XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_HIGH        0x13ff
#define XCISP_LITE_CTRL_WIDTH_GAMMA_LUT_TABLE            8
#define XCISP_LITE_CTRL_DEPTH_GAMMA_LUT_TABLE            768
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_BASE                0x1800
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_HIGH                0x1fff
#define XCISP_LITE_CTRL_WIDTH_OSD_RAM                    8
#define XCISP_LITE_CTRL_DEPTH_OSD_RAM                    2048
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_HIST_BASE       0x2000
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_HIST_HIGH       0x3fff
#define XCISP_LITE_CTRL_WIDTH_STAT_AE_OUT_HIST           36
#define XCISP_LITE_CTRL_DEPTH_STAT_AE_OUT_HIST           1024
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_1_BASE              0x4000
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_1_HIGH              0x47ff
#define XCISP_LITE_CTRL_WIDTH_OSD_RAM_1                  8
#define XCISP_LITE_CTRL_DEPTH_OSD_RAM_1                  2048

/* from top_pipeline.hpp */
#define TOP_CFG_BAYER                        0
#define TOP_CFG_RESOLUTION                   4
#define TOP_CFG_ENABLE                       8
#define TOP_CFG_VIP0_ENABLE                  12
#define TOP_CFG_VIP1_ENABLE                  16
#define TOP_CFG_DPC_THRESHOLD                20
#define TOP_CFG_DPC_S_THRESHOLD              24
#define TOP_CFG_BLC_BLACK_VAL                28
#define TOP_CFG_BLC_MUL_COEFF                36
#define TOP_CFG_BLC_S_BLACK_VAL              44
#define TOP_CFG_BLC_S_MUL_COEFF              52
#define TOP_CFG_HDR_RATIO                    60 /* U8.8 */
#define TOP_CFG_HDR_TH                       64 /* [15:0] th_lo, [31:16] th_hi */
#define TOP_CFG_HDR_SAT_NOISE                68 /* [15:0] sat_th, [31:16] noise_th */
#define TOP_CFG_HDR_MOTION_TH                72
#define TOP_CFG_BNR_SPATIAL_WEIGHT_KERNEL_1  76  /* 5x5, 25 bytes */
#define TOP_CFG_BNR_SPATIAL_WEIGHT_KERNEL_2  104 /* 4x4, 16 bytes */
#define TOP_CFG_DGAIN_GAIN                   124
#define TOP_CFG_LSC_GRID_WIDTH               128
#define TOP_CFG_LSC_GRID_HEIGHT              132
#define TOP_CFG_LSC_GRID_WIDTH_MUL           136
#define TOP_CFG_LSC_GRID_WIDTH_RSHIFT        140
#define TOP_CFG_LSC_GRID_HEIGHT_MUL          144
#define TOP_CFG_LSC_GRID_HEIGHT_RSHIFT       148
#define TOP_CFG_STAT_AE_RECT                 152
#define TOP_CFG_STAT_AWB_RECT                160
#define TOP_CFG_STAT_AWB_MIN_VAL             168
#define TOP_CFG_STAT_AWB_MAX_VAL             176
#define TOP_CFG_STAT_AF_RECT                 184
#define TOP_CFG_STAT_AF_THRESHOLD            192
#define TOP_CFG_WB_GAIN                      196
#define TOP_CFG_CCM_MATRIX                   204
#define TOP_CFG_TDN_CTRL                     224 /* [0] sad3, [3:1] sad_shift, [4] chroma; 228..231 reserved */
#define TOP_CFG_YNR_SPATIAL_WEIGHT_KERNEL    232
#define TOP_CFG_YNR_CNR_LEVEL                284
#define TOP_CFG_EE_STRENGTH                  288
#define TOP_CFG_VIP0_CROP_RECT               292
#define TOP_CFG_VIP0_DSCALE_RESOLUTION       300 /* [15:0] out_width, [31:16] out_height */
#define TOP_CFG_VIP0_OSD_RECT                304
#define TOP_CFG_VIP0_OSD_COLOR_FG            312
#define TOP_CFG_VIP0_OSD_COLOR_BG            316
#define TOP_CFG_VIP0_OSD_BLEND               320
#define TOP_CFG_VIP0_YUV444TO422_MODE        324
#define TOP_CFG_VIP1_CROP_RECT               328
#define TOP_CFG_VIP1_DSCALE_RESOLUTION       336 /* [15:0] out_width, [31:16] out_height */
#define TOP_CFG_VIP1_OSD_RECT                340
#define TOP_CFG_VIP1_OSD_COLOR_FG            348
#define TOP_CFG_VIP1_OSD_COLOR_BG            352
#define TOP_CFG_VIP1_OSD_BLEND               356
#define TOP_CFG_VIP1_YUV444TO422_MODE        360
#define TOP_ISP_CFG_BYTES                    364
#define TOP_ISP_CFG_SIZE                     ((TOP_ISP_CFG_BYTES + 3) / 4)

#define TOP_STAT_AE_OUT_CNT                  0
#define TOP_STAT_AE_OUT_SUM                  32
#define TOP_STAT_AWB_OUT_CNT                 64
#define TOP_STAT_AWB_OUT_SUM                 88
#define TOP_STAT_AF_OUT_FV                   112
#define TOP_STAT_AF_OUT_CNT                  128
#define TOP_STAT_OUT_BYTES                   144
#define TOP_STAT_OUT_SIZE                    ((TOP_STAT_OUT_BYTES + 3) / 4)

// for isp_enable/vip_enable
#define TOP_ISP_EN_BIT_DPC                   0
#define TOP_ISP_EN_BIT_DPC_S                 1
#define TOP_ISP_EN_BIT_BLC                   2
#define TOP_ISP_EN_BIT_BLC_S                 3
#define TOP_ISP_EN_BIT_HDR                   4
#define TOP_ISP_EN_BIT_BNR                   5
#define TOP_ISP_EN_BIT_DGAIN                 6
#define TOP_ISP_EN_BIT_LSC                   7
#define TOP_ISP_EN_BIT_DEMOSAIC              8
#define TOP_ISP_EN_BIT_WB                    9
#define TOP_ISP_EN_BIT_CCM                   10
#define TOP_ISP_EN_BIT_DRC                   11
#define TOP_ISP_EN_BIT_GAMMA                 12
#define TOP_ISP_EN_BIT_CSC                   13
#define TOP_ISP_EN_BIT_TDN                   14
#define TOP_ISP_EN_BIT_YUVNR                 15
#define TOP_ISP_EN_BIT_EE                    16
#define TOP_ISP_EN_BIT_STAT_AE               17
#define TOP_ISP_EN_BIT_STAT_AWB              18
#define TOP_ISP_EN_BIT_STAT_AF               19
#define TOP_VIP_EN_BIT_YUV2RGB               0
#define TOP_VIP_EN_BIT_CROP                  1
#define TOP_VIP_EN_BIT_DSCALE                2
#define TOP_VIP_EN_BIT_OSD                   3
#define TOP_VIP_EN_BIT_YUV444TO422           4


#define TOP_ISP_EN_MASK_DPC            (1UL << TOP_ISP_EN_BIT_DPC        )
#define TOP_ISP_EN_MASK_DPC_S          (1UL << TOP_ISP_EN_BIT_DPC_S      )
#define TOP_ISP_EN_MASK_BLC            (1UL << TOP_ISP_EN_BIT_BLC        )
#define TOP_ISP_EN_MASK_BLC_S          (1UL << TOP_ISP_EN_BIT_BLC_S      )
#define TOP_ISP_EN_MASK_HDR            (1UL << TOP_ISP_EN_BIT_HDR        )
#define TOP_ISP_EN_MASK_BNR            (1UL << TOP_ISP_EN_BIT_BNR        )
#define TOP_ISP_EN_MASK_DGAIN          (1UL << TOP_ISP_EN_BIT_DGAIN      )
#define TOP_ISP_EN_MASK_LSC            (1UL << TOP_ISP_EN_BIT_LSC        )
#define TOP_ISP_EN_MASK_DEMOSAIC       (1UL << TOP_ISP_EN_BIT_DEMOSAIC   )
#define TOP_ISP_EN_MASK_WB             (1UL << TOP_ISP_EN_BIT_WB         )
#define TOP_ISP_EN_MASK_CCM            (1UL << TOP_ISP_EN_BIT_CCM        )
#define TOP_ISP_EN_MASK_DRC            (1UL << TOP_ISP_EN_BIT_DRC        )
#define TOP_ISP_EN_MASK_GAMMA          (1UL << TOP_ISP_EN_BIT_GAMMA      )
#define TOP_ISP_EN_MASK_CSC            (1UL << TOP_ISP_EN_BIT_CSC        )
#define TOP_ISP_EN_MASK_YUVNR          (1UL << TOP_ISP_EN_BIT_YUVNR      )
#define TOP_ISP_EN_MASK_TDN            (1UL << TOP_ISP_EN_BIT_TDN        )
#define TOP_ISP_EN_MASK_EE             (1UL << TOP_ISP_EN_BIT_EE         )
#define TOP_ISP_EN_MASK_STAT_AE        (1UL << TOP_ISP_EN_BIT_STAT_AE    )
#define TOP_ISP_EN_MASK_STAT_AWB       (1UL << TOP_ISP_EN_BIT_STAT_AWB   )
#define TOP_ISP_EN_MASK_STAT_AF        (1UL << TOP_ISP_EN_BIT_STAT_AF    )
#define TOP_VIP_EN_MASK_YUV2RGB        (1UL << TOP_VIP_EN_BIT_YUV2RGB    )
#define TOP_VIP_EN_MASK_CROP           (1UL << TOP_VIP_EN_BIT_CROP       )
#define TOP_VIP_EN_MASK_DSCALE         (1UL << TOP_VIP_EN_BIT_DSCALE     )
#define TOP_VIP_EN_MASK_OSD            (1UL << TOP_VIP_EN_BIT_OSD        )
#define TOP_VIP_EN_MASK_YUV444TO422    (1UL << TOP_VIP_EN_BIT_YUV444TO422)

#define ISP_CFG_ADDR(_off)   (XCISP_LITE_CTRL_ADDR_ISP_CFG_BASE + (_off))
#define STAT_OUT_ADDR(_off)  (XCISP_LITE_CTRL_ADDR_STAT_OUT_BASE + (_off))

////////////////////////////////////////////////////////////////////////////

/* Pad index matches cisp_lite ports in cisp_lite_kv260_pl.dtsi */
#define ISP_PAD_SINK        0 /* port@0 long raw in */
#define ISP_PAD_SINK_S      1 /* port@1 short raw in */
#define ISP_PAD_SOURCE      2 /* port@2 vip0 out */
#define ISP_PAD_SOURCE_1    3 /* port@3 vip1 out */
#define ISP_PAD_TDN_SINK    4 /* port@4 tdn ref in, vuy888 */
#define ISP_PAD_TDN_SOURCE  5 /* port@5 tdn ref out, vuy888 */
#define ISP_MEDIA_PADS      6

#define ISP_DRIVER_NAME     "cisp-lite"
#define ISP_BUS_NAME        "platform:" ISP_DRIVER_NAME
#define ISP_STAT_DEV_NAME   ISP_DRIVER_NAME "_stat"

struct isp_stat_buffer {
    struct vb2_v4l2_buffer vb;
    struct list_head list_node;
};

struct isp_stat_node {
    struct video_device vdev;
    struct vb2_queue queue;
    struct mutex vlock; /* ioctl serialization mutex */
    struct media_pad pad;
    spinlock_t lock; /* locks the buffers list 'stat' */
    struct list_head buf_list;
};

struct isp_state {
    struct v4l2_subdev subdev;
    struct media_pad pads[ISP_MEDIA_PADS];
    struct device *dev;
    struct clk *ap_clk;
    struct gpio_desc *rst_gpio;
    void __iomem *iomem;

    /* used to protect access to this struct */
    struct mutex lock;
    u8 bayer;
    struct v4l2_mbus_framefmt pad_format[ISP_MEDIA_PADS];
    bool streaming;
    u32 frame_sequence;

    struct v4l2_ctrl_handler config_ctrls;
    struct isp_stat_node    stat_node;
};

static inline struct isp_state *to_ispstate(struct v4l2_subdev *subdev)
{
    return container_of(subdev, struct isp_state, subdev);
}

/*
 * Register related operations
 */
static inline u32 isp_read8(struct isp_state *isp, u32 addr)
{
    return ioread8(isp->iomem + addr);
}
static inline void isp_write8(struct isp_state *isp, u32 addr, u8 value)
{
    iowrite8(value, isp->iomem + addr);
}
static inline u16 isp_read16(struct isp_state *isp, u32 addr)
{
    return ioread16(isp->iomem + addr);
}
static inline void isp_write16(struct isp_state *isp, u32 addr, u16 value)
{
    iowrite16(value, isp->iomem + addr);
}
static inline u32 isp_read32(struct isp_state *isp, u32 addr)
{
    return ioread32(isp->iomem + addr);
}
static inline void isp_write32(struct isp_state *isp, u32 addr, u32 value)
{
    iowrite32(value, isp->iomem + addr);
}

/////////////////////////////////////////////////////////////////////////////
// ISP config/statistics

static int isp_start (struct isp_state *isp)
{
    u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL) & 0x80;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL, data | 0x01);
    dev_info(isp->dev, "trigger isp");
    return 0;
}

// static int isp_is_done (struct isp_state *isp)
// {
//     u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL);
//     return (data >> 1) & 0x1;
// }

static int isp_is_idle (struct isp_state *isp)
{
    u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL);
    return (data >> 2) & 0x1;
}

// static int isp_is_ready (struct isp_state *isp)
// {
//     u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL);
//     return (data >> 3) & 0x1;
// }

static int isp_enable_auto_restart (struct isp_state *isp, int enable)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL, (enable ? 0x80 : 0x00));
    return 0;
}

static int isp_is_auto_restart (struct isp_state *isp)
{
    u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_AP_CTRL);
    return (data >> 7) & 1;
}

static int isp_enable_global_interrupt (struct isp_state *isp)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_GIE, 0x01);
    return 0;
}

static int isp_disable_global_interrupt (struct isp_state *isp)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_GIE, 0x00);
    return 0;
}

static int isp_enable_interrupt (struct isp_state *isp, u32 mask)
{
    u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_IER);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_IER, data | mask);
    return 0;
}

static int isp_disable_interrupt (struct isp_state *isp, u32 mask)
{
    u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_IER);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_IER, data & (~mask));
    return 0;
}

static int isp_get_interrupt_status (struct isp_state *isp)
{
    u32 data = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ISR);
    return data;
}

static int isp_get_bayer(struct isp_state *isp)
{
    u8 data = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_BAYER));
    return data & 3;
}

static int isp_set_bayer(struct isp_state *isp, u8 bayer)
{
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_BAYER), bayer & 3);
    return 0;
}

static int isp_get_width(struct isp_state *isp)
{
    u16 data = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_RESOLUTION));
    return data;
}

static int isp_set_width(struct isp_state *isp, u16 width)
{
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_RESOLUTION), width);
    return 0;
}

static int isp_get_height(struct isp_state *isp)
{
    u16 data = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_RESOLUTION + 2));
    return data;
}

static int isp_set_height(struct isp_state *isp, u16 height)
{
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_RESOLUTION + 2), height);
    return 0;
}

static int isp_get_top (struct isp_state *isp, struct cisp_lite_top *top)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    *(u32*)top = top_en;
    return 0;
}

static int isp_set_top (struct isp_state *isp, const struct cisp_lite_top *top)
{
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), *(u32*)top);
    dev_info(isp->dev, "TOP enable %08x", *(u32*)top);
    return 0;
}

static int isp_get_dpc (struct isp_state *isp, struct cisp_lite_dpc *dpc)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    u16 thresh = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_DPC_THRESHOLD));
    dpc->enabled   = !!(top_en & TOP_ISP_EN_MASK_DPC);
    dpc->threshold = thresh;
    return 0;
}

static int isp_set_dpc (struct isp_state *isp, const struct cisp_lite_dpc *dpc)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = dpc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DPC) :
        (top_en & ~TOP_ISP_EN_MASK_DPC) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_DPC_THRESHOLD), dpc->threshold);
    dev_info(isp->dev, "DPC %s threshold %u", dpc->enabled ? "enable":"disable", dpc->threshold);
    return 0;
}

static int isp_get_blc (struct isp_state *isp, struct cisp_lite_blc *blc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    blc->enabled   = !!(top_en & TOP_ISP_EN_MASK_BLC);
    for (i = 0; i < ARRAY_SIZE(blc->black_val); i++) {
        blc->black_val[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_BLACK_VAL) + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(blc->mul_coeff); i++) {
        blc->mul_coeff[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_MUL_COEFF) + i * 2);
    }
    return 0;
}

static int isp_set_blc (struct isp_state *isp, const struct cisp_lite_blc *blc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = blc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_BLC) :
        (top_en & ~TOP_ISP_EN_MASK_BLC) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(blc->black_val); i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_BLACK_VAL) + i * 2, blc->black_val[i]);
    }
    for (i = 0; i < ARRAY_SIZE(blc->mul_coeff); i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_MUL_COEFF) + i * 2, blc->mul_coeff[i]);
    }
    dev_info(isp->dev, "BLC %s black_val[%u,%u,%u,%u] mul_coeff[%u,%u,%u,%u]",
            blc->enabled ? "enable":"disable",
            blc->black_val[0], blc->black_val[1], blc->black_val[2], blc->black_val[3],
            blc->mul_coeff[0], blc->mul_coeff[1], blc->mul_coeff[2], blc->mul_coeff[3]);
    return 0;
}

static int isp_get_dpc_s(struct isp_state *isp, struct cisp_lite_dpc *dpc)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    u16 thresh = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_DPC_S_THRESHOLD));
    dpc->enabled   = !!(top_en & TOP_ISP_EN_MASK_DPC_S);
    dpc->threshold = thresh;
    return 0;
}

static int isp_set_dpc_s(struct isp_state *isp, const struct cisp_lite_dpc *dpc)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = dpc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DPC_S) :
        (top_en & ~TOP_ISP_EN_MASK_DPC_S) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_DPC_S_THRESHOLD), dpc->threshold);
    dev_info(isp->dev, "DPC_S %s threshold %u", dpc->enabled ? "enable":"disable", dpc->threshold);
    return 0;
}

static int isp_get_blc_s(struct isp_state *isp, struct cisp_lite_blc *blc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    blc->enabled   = !!(top_en & TOP_ISP_EN_MASK_BLC_S);
    for (i = 0; i < ARRAY_SIZE(blc->black_val); i++) {
        blc->black_val[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_S_BLACK_VAL) + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(blc->mul_coeff); i++) {
        blc->mul_coeff[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_S_MUL_COEFF) + i * 2);
    }
    return 0;
}

static int isp_set_blc_s(struct isp_state *isp, const struct cisp_lite_blc *blc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = blc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_BLC_S) :
        (top_en & ~TOP_ISP_EN_MASK_BLC_S) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(blc->black_val); i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_S_BLACK_VAL) + i * 2, blc->black_val[i]);
    }
    for (i = 0; i < ARRAY_SIZE(blc->mul_coeff); i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_BLC_S_MUL_COEFF) + i * 2, blc->mul_coeff[i]);
    }
    dev_info(isp->dev, "BLC_S %s black_val[%u,%u,%u,%u] mul_coeff[%u,%u,%u,%u]",
            blc->enabled ? "enable":"disable",
            blc->black_val[0], blc->black_val[1], blc->black_val[2], blc->black_val[3],
            blc->mul_coeff[0], blc->mul_coeff[1], blc->mul_coeff[2], blc->mul_coeff[3]);
    return 0;
}

static int isp_get_hdr(struct isp_state *isp, struct cisp_lite_hdr *hdr)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    u32 th = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_HDR_TH));
    u32 sat_noise = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_HDR_SAT_NOISE));
    hdr->enabled   = !!(top_en & TOP_ISP_EN_MASK_HDR);
    hdr->ratio     = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_HDR_RATIO));
    hdr->th_lo     = th & 0xffff;
    hdr->th_hi     = th >> 16;
    hdr->sat_th    = sat_noise & 0xffff;
    hdr->noise_th  = sat_noise >> 16;
    hdr->motion_th = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_HDR_MOTION_TH));
    return 0;
}

static int isp_set_hdr(struct isp_state *isp, const struct cisp_lite_hdr *hdr)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = hdr->enabled ?
        (top_en |  TOP_ISP_EN_MASK_HDR) :
        (top_en & ~TOP_ISP_EN_MASK_HDR) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_HDR_RATIO), hdr->ratio);
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_HDR_TH),
            ((u32)hdr->th_hi << 16) | hdr->th_lo);
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_HDR_SAT_NOISE),
            ((u32)hdr->noise_th << 16) | hdr->sat_th);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_HDR_MOTION_TH), hdr->motion_th);
    dev_info(isp->dev, "HDR %s ratio %u th[%u,%u] sat %u noise %u motion %u",
            hdr->enabled ? "enable" : "disable",
            hdr->ratio, hdr->th_lo, hdr->th_hi,
            hdr->sat_th, hdr->noise_th, hdr->motion_th);
    return 0;
}

static int isp_get_bnr (struct isp_state *isp, struct cisp_lite_bnr *bnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    bnr->enabled = !!(top_en & TOP_ISP_EN_MASK_BNR);
    for (i = 0; i < ARRAY_SIZE(bnr->spatial_weight_kernel_1); i++) {
        bnr->spatial_weight_kernel_1[i] = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_BNR_SPATIAL_WEIGHT_KERNEL_1) + i);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->spatial_weight_kernel_2); i++) {
        bnr->spatial_weight_kernel_2[i] = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_BNR_SPATIAL_WEIGHT_KERNEL_2) + i);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->range_weight_table); i++) {
        bnr->range_weight_table[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_BNR_RANGE_WEIGHT_TABLE_BASE + i);
    }
    return 0;
}

static int isp_set_bnr (struct isp_state *isp, const struct cisp_lite_bnr *bnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = bnr->enabled ?
        (top_en |  TOP_ISP_EN_MASK_BNR) :
        (top_en & ~TOP_ISP_EN_MASK_BNR) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(bnr->spatial_weight_kernel_1); i++) {
        isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_BNR_SPATIAL_WEIGHT_KERNEL_1) + i, bnr->spatial_weight_kernel_1[i]);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->spatial_weight_kernel_2); i++) {
        isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_BNR_SPATIAL_WEIGHT_KERNEL_2) + i, bnr->spatial_weight_kernel_2[i]);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->range_weight_table); i++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_BNR_RANGE_WEIGHT_TABLE_BASE + i, bnr->range_weight_table[i]);
    }
    dev_info(isp->dev, "BNR %s weight[0,1,8,16,32]=[%u,%u,%u,%u,%u]",
            bnr->enabled ? "enable" : "disable",
            bnr->range_weight_table[0], bnr->range_weight_table[1],
            bnr->range_weight_table[8], bnr->range_weight_table[16],
            bnr->range_weight_table[32]);
    for (i = 0; i < 5; i++) {
        dev_info(isp->dev, "BNR spatial_weight_kernel_1 %u [%u,%u,%u,%u,%u]", i * 5,
                bnr->spatial_weight_kernel_1[i * 5 + 0], bnr->spatial_weight_kernel_1[i * 5 + 1],
                bnr->spatial_weight_kernel_1[i * 5 + 2], bnr->spatial_weight_kernel_1[i * 5 + 3],
                bnr->spatial_weight_kernel_1[i * 5 + 4]);
    }
    for (i = 0; i < 4; i++) {
        dev_info(isp->dev, "BNR spatial_weight_kernel_2 %u [%u,%u,%u,%u]", i * 4,
                bnr->spatial_weight_kernel_2[i * 4 + 0], bnr->spatial_weight_kernel_2[i * 4 + 1],
                bnr->spatial_weight_kernel_2[i * 4 + 2], bnr->spatial_weight_kernel_2[i * 4 + 3]);
    }
    return 0;
}

static int isp_get_dgain (struct isp_state *isp, struct cisp_lite_dgain *dgain)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    dgain->enabled = !!(top_en & TOP_ISP_EN_MASK_DGAIN);
    dgain->gain = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_DGAIN_GAIN));
    return 0;
}

static int isp_set_dgain (struct isp_state *isp, const struct cisp_lite_dgain *dgain)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = dgain->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DGAIN) :
        (top_en & ~TOP_ISP_EN_MASK_DGAIN) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_DGAIN_GAIN), dgain->gain);
    dev_info(isp->dev, "DGAIN %s gain %u", dgain->enabled ? "enable" : "disable", dgain->gain);
    return 0;
}

static int isp_get_lsc (struct isp_state *isp, struct cisp_lite_lsc *lsc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    lsc->enabled = !!(top_en & TOP_ISP_EN_MASK_LSC);
    lsc->grid_width = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_WIDTH));
    lsc->grid_height = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_HEIGHT));
    lsc->grid_width_mul = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_WIDTH_MUL));
    lsc->grid_width_rshift = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_WIDTH_RSHIFT));
    lsc->grid_height_mul = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_HEIGHT_MUL));
    lsc->grid_height_rshift = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_HEIGHT_RSHIFT));
    for (i = 0; i < ARRAY_SIZE(lsc->grid_gain_table); i++) {
        lsc->grid_gain_table[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_BASE + i * 2);
    }
    return 0;
}

static int isp_set_lsc (struct isp_state *isp, const struct cisp_lite_lsc *lsc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = lsc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_LSC) :
        (top_en & ~TOP_ISP_EN_MASK_LSC) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_WIDTH), lsc->grid_width);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_HEIGHT), lsc->grid_height);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_WIDTH_MUL), lsc->grid_width_mul);
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_WIDTH_RSHIFT), lsc->grid_width_rshift);
    isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_HEIGHT_MUL), lsc->grid_height_mul);
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_LSC_GRID_HEIGHT_RSHIFT), lsc->grid_height_rshift);
    for (i = 0; i < ARRAY_SIZE(lsc->grid_gain_table); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_BASE + i * 2, lsc->grid_gain_table[i]);
    }
    dev_info(isp->dev, "LSC %s grid width %u height %u width_mul_rshift %u,%u height_mul_rshift %u,%u",
        lsc->enabled ? "enable" : "disable",
        lsc->grid_width, lsc->grid_height,
        lsc->grid_width_mul, lsc->grid_width_rshift,
        lsc->grid_height_mul, lsc->grid_height_rshift);
    if (lsc->enabled) {
        for (i = 0; i < ARRAY_SIZE(lsc->grid_gain_table) / 16; i ++) {
            dev_info(isp->dev, "LSC grid_gain_table %u [%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]", i * 16,
                    lsc->grid_gain_table[i*16 + 0],  lsc->grid_gain_table[i*16 + 1],  lsc->grid_gain_table[i*16 + 2],  lsc->grid_gain_table[i*16 + 3], 
                    lsc->grid_gain_table[i*16 + 4],  lsc->grid_gain_table[i*16 + 5],  lsc->grid_gain_table[i*16 + 6],  lsc->grid_gain_table[i*16 + 7], 
                    lsc->grid_gain_table[i*16 + 8],  lsc->grid_gain_table[i*16 + 9],  lsc->grid_gain_table[i*16 + 10], lsc->grid_gain_table[i*16 + 11], 
                    lsc->grid_gain_table[i*16 + 12], lsc->grid_gain_table[i*16 + 13], lsc->grid_gain_table[i*16 + 14], lsc->grid_gain_table[i*16 + 15]);
        }
    }
    return 0;
}

static int isp_get_demosaic (struct isp_state *isp, struct cisp_lite_demosaic *demosaic)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    demosaic->enabled   = !!(top_en & TOP_ISP_EN_MASK_DEMOSAIC);
    return 0;
}

static int isp_set_demosaic (struct isp_state *isp, const struct cisp_lite_demosaic *demosaic)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = demosaic->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DEMOSAIC) :
        (top_en & ~TOP_ISP_EN_MASK_DEMOSAIC) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    dev_info(isp->dev, "Demosaic %s", demosaic->enabled ? "enable" : "disable");
    return 0;
}

static int isp_get_wb(struct isp_state *isp, struct cisp_lite_wb *wb)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    wb->enabled = !!(top_en & TOP_ISP_EN_MASK_WB);
    for (i = 0; i < ARRAY_SIZE(wb->gain); i++) {
        wb->gain[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_WB_GAIN) + i * 2);
    }
    return 0;
}

static int isp_set_wb(struct isp_state *isp, const struct cisp_lite_wb *wb)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = wb->enabled ?
        (top_en |  TOP_ISP_EN_MASK_WB) :
        (top_en & ~TOP_ISP_EN_MASK_WB) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(wb->gain); i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_WB_GAIN) + i * 2, wb->gain[i]);
    }
    dev_info(isp->dev, "WB %s gain [%u,%u,%u]",
            wb->enabled ? "enable" : "disable",
            wb->gain[0], wb->gain[1], wb->gain[2]);
    return 0;
}

static int isp_get_ccm(struct isp_state *isp, struct cisp_lite_ccm *ccm)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    ccm->enabled = !!(top_en & TOP_ISP_EN_MASK_CCM);
    for (i = 0; i < ARRAY_SIZE(ccm->matrix); i++) {
        ccm->matrix[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_CCM_MATRIX) + i * 2);
    }
    return 0;
}

static int isp_set_ccm(struct isp_state *isp, const struct cisp_lite_ccm *ccm)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = ccm->enabled ?
        (top_en |  TOP_ISP_EN_MASK_CCM) :
        (top_en & ~TOP_ISP_EN_MASK_CCM) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(ccm->matrix); i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_CCM_MATRIX) + i * 2, ccm->matrix[i]);
    }
    dev_info(isp->dev, "CCM %s matrix [[%d,%d,%d],[%d,%d,%d],[%d,%d,%d]]",
            ccm->enabled ? "enable" : "disable",
            ccm->matrix[0], ccm->matrix[1], ccm->matrix[2],
            ccm->matrix[3], ccm->matrix[4], ccm->matrix[5],
            ccm->matrix[6], ccm->matrix[7], ccm->matrix[8]);
    return 0;
}

static int isp_get_drc(struct isp_state *isp, struct cisp_lite_drc *drc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    drc->enabled = !!(top_en & TOP_ISP_EN_MASK_DRC);
    for (i = 0; i < ARRAY_SIZE(drc->lut_table); i++) {
        drc->lut_table[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_DRC_LUT_TABLE_BASE + i);
    }
    return 0;
}

static int isp_set_drc(struct isp_state *isp, const struct cisp_lite_drc *drc)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = drc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DRC) :
        (top_en & ~TOP_ISP_EN_MASK_DRC) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(drc->lut_table); i++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_DRC_LUT_TABLE_BASE + i, drc->lut_table[i]);
    }
    dev_info(isp->dev, "DRC %s lut[0,16,32,64,128,255]=[%u,%u,%u,%u,%u,%u]",
            drc->enabled ? "enable" : "disable",
            drc->lut_table[0], drc->lut_table[16], drc->lut_table[32],
            drc->lut_table[64], drc->lut_table[128], drc->lut_table[255]);
    return 0;
}

static int isp_get_gamma(struct isp_state *isp, struct cisp_lite_gamma *gamma)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    gamma->enabled = !!(top_en & TOP_ISP_EN_MASK_GAMMA);
    for (i = 0; i < ARRAY_SIZE(gamma->lut_table); i ++) {
        gamma->lut_table[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_BASE + i);
    }
    return 0;
}

static int isp_set_gamma(struct isp_state *isp, const struct cisp_lite_gamma *gamma)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = gamma->enabled ?
        (top_en |  TOP_ISP_EN_MASK_GAMMA) :
        (top_en & ~TOP_ISP_EN_MASK_GAMMA) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(gamma->lut_table); i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_BASE + i, gamma->lut_table[i]);
    }
    dev_info(isp->dev, "Gamma %s", gamma->enabled ? "enable" : "disable");
    if (gamma->enabled) {
        for (i = 0; i < ARRAY_SIZE(gamma->lut_table) / 16; i ++) {
            dev_info(isp->dev, "Gamma %u [%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]", i * 16,
                    gamma->lut_table[i*16 + 0], gamma->lut_table[i*16 + 1], gamma->lut_table[i*16 + 2], gamma->lut_table[i*16 + 3], 
                    gamma->lut_table[i*16 + 4], gamma->lut_table[i*16 + 5], gamma->lut_table[i*16 + 6], gamma->lut_table[i*16 + 7], 
                    gamma->lut_table[i*16 + 8], gamma->lut_table[i*16 + 9], gamma->lut_table[i*16 + 10], gamma->lut_table[i*16 + 11], 
                    gamma->lut_table[i*16 + 12], gamma->lut_table[i*16 + 13], gamma->lut_table[i*16 + 14], gamma->lut_table[i*16 + 15]);
        }
    }
    return 0;
}

static int isp_get_csc(struct isp_state *isp, struct cisp_lite_csc *csc)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    csc->enabled = !!(top_en & TOP_ISP_EN_MASK_CSC);
    return 0;
}

static int isp_set_csc(struct isp_state *isp, const struct cisp_lite_csc *csc)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = csc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_CSC) :
        (top_en & ~TOP_ISP_EN_MASK_CSC) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    dev_info(isp->dev, "CSC %s", csc->enabled ? "enable" : "disable");
    return 0;
}

static int isp_get_yuvnr(struct isp_state *isp, struct cisp_lite_yuvnr *yuvnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    yuvnr->enabled = !!(top_en & TOP_ISP_EN_MASK_YUVNR);
    for (i = 0; i < ARRAY_SIZE(yuvnr->spatial_weight_kernel); i ++) {
        yuvnr->spatial_weight_kernel[i] = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_YNR_SPATIAL_WEIGHT_KERNEL) + i);
    }
    for (i = 0; i < ARRAY_SIZE(yuvnr->range_weight_table); i ++) {
        yuvnr->range_weight_table[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_YNR_RANGE_WEIGHT_TABLE_BASE + i);
    }
    yuvnr->cnr_nr_level = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_YNR_CNR_LEVEL));
    return 0;
}

static int isp_set_yuvnr(struct isp_state *isp, const struct cisp_lite_yuvnr *yuvnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = yuvnr->enabled ?
        (top_en |  TOP_ISP_EN_MASK_YUVNR) :
        (top_en & ~TOP_ISP_EN_MASK_YUVNR) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(yuvnr->spatial_weight_kernel); i ++) {
        isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_YNR_SPATIAL_WEIGHT_KERNEL) + i, yuvnr->spatial_weight_kernel[i]);
    }
    for (i = 0; i < ARRAY_SIZE(yuvnr->range_weight_table); i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_YNR_RANGE_WEIGHT_TABLE_BASE + i, yuvnr->range_weight_table[i]);
    }
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_YNR_CNR_LEVEL), yuvnr->cnr_nr_level);
    dev_info(isp->dev, "YUVNR %s cnr_nr_level %u lut[0,1,8,16,32,64]=[%u,%u,%u,%u,%u,%u]",
            yuvnr->enabled ? "enable" : "disable",
            yuvnr->cnr_nr_level,
            yuvnr->range_weight_table[0], yuvnr->range_weight_table[1],
            yuvnr->range_weight_table[8], yuvnr->range_weight_table[16],
            yuvnr->range_weight_table[32], yuvnr->range_weight_table[64]);
    for (i = 0; i < 7; i ++) {
        dev_info(isp->dev, "YUVNR spatial_weight_kernel %u [%u,%u,%u,%u,%u,%u,%u]", i * 7,
                    yuvnr->spatial_weight_kernel[i*7 + 0],
                    yuvnr->spatial_weight_kernel[i*7 + 1],
                    yuvnr->spatial_weight_kernel[i*7 + 2],
                    yuvnr->spatial_weight_kernel[i*7 + 3],
                    yuvnr->spatial_weight_kernel[i*7 + 4],
                    yuvnr->spatial_weight_kernel[i*7 + 5],
                    yuvnr->spatial_weight_kernel[i*7 + 6]);
    }
    return 0;
}

static int isp_get_tdn(struct isp_state *isp, struct cisp_lite_tdn *tdn)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    u8 ctrl = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_TDN_CTRL));
    tdn->enabled   = !!(top_en & TOP_ISP_EN_MASK_TDN);
    tdn->sad3      = ctrl & 0x1;
    tdn->sad_shift = (ctrl >> 1) & 0x7;
    tdn->chroma    = (ctrl >> 4) & 0x1;
    for (i = 0; i < ARRAY_SIZE(tdn->alpha_lut); i++) {
        tdn->alpha_lut[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_TDN_ALPHA_LUT_BASE + i);
    }
    return 0;
}

static int isp_set_tdn(struct isp_state *isp, const struct cisp_lite_tdn *tdn)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    u8 ctrl = (tdn->sad3 & 0x1) | ((tdn->sad_shift & 0x7) << 1) | ((tdn->chroma & 0x1) << 4);
    top_en = tdn->enabled ?
        (top_en |  TOP_ISP_EN_MASK_TDN) :
        (top_en & ~TOP_ISP_EN_MASK_TDN) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_TDN_CTRL), ctrl);
    for (i = 0; i < ARRAY_SIZE(tdn->alpha_lut); i++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_TDN_ALPHA_LUT_BASE + i, tdn->alpha_lut[i]);
    }
    dev_info(isp->dev, "TDN %s sad3 %u sad_shift %u chroma %u alpha[0,23,24]=[%u,%u,%u]",
            tdn->enabled ? "enable" : "disable",
            tdn->sad3, tdn->sad_shift, tdn->chroma,
            tdn->alpha_lut[0], tdn->alpha_lut[23], tdn->alpha_lut[24]);
    return 0;
}

static int isp_get_ee(struct isp_state *isp, struct cisp_lite_ee *ee)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    ee->enabled = !!(top_en & TOP_ISP_EN_MASK_EE);
    ee->strength = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_EE_STRENGTH));
    return 0;
}

static int isp_set_ee(struct isp_state *isp, const struct cisp_lite_ee *ee)
{
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = ee->enabled ?
        (top_en |  TOP_ISP_EN_MASK_EE) :
        (top_en & ~TOP_ISP_EN_MASK_EE) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_EE_STRENGTH), ee->strength);
    dev_info(isp->dev, "EE %s strength %u", ee->enabled ? "enable" : "disable", ee->strength);
    return 0;
}

static int isp_get_stat_ae_cfg(struct isp_state *isp, struct cisp_lite_stat_ae_cfg *ae_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    ae_cfg->enabled = !!(top_en & TOP_ISP_EN_MASK_STAT_AE);
    for (i = 0; i < ARRAY_SIZE(ae_cfg->rect); i ++) {
        ae_cfg->rect[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AE_RECT) + i * 2);
    }
    return 0;
}

static int isp_set_stat_ae_cfg(struct isp_state *isp, const struct cisp_lite_stat_ae_cfg *ae_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = ae_cfg->enabled ?
        (top_en |  TOP_ISP_EN_MASK_STAT_AE) :
        (top_en & ~TOP_ISP_EN_MASK_STAT_AE) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(ae_cfg->rect); i ++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AE_RECT) + i * 2, ae_cfg->rect[i]);
    }
    dev_info(isp->dev, "CFG_AE %s rect [%u,%u,%u,%u]",
            ae_cfg->enabled ? "enable" : "disable",
            ae_cfg->rect[0], ae_cfg->rect[1], ae_cfg->rect[2], ae_cfg->rect[3]);
    return 0;
}

static int isp_get_stat_awb_cfg(struct isp_state *isp, struct cisp_lite_stat_awb_cfg *awb_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    awb_cfg->enabled = !!(top_en & TOP_ISP_EN_MASK_STAT_AWB);
    for (i = 0; i < ARRAY_SIZE(awb_cfg->rect); i ++) {
        awb_cfg->rect[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AWB_RECT) + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->min_val); i ++) {
        awb_cfg->min_val[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AWB_MIN_VAL) + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->max_val); i ++) {
        awb_cfg->max_val[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AWB_MAX_VAL) + i * 2);
    }
    return 0;
}

static int isp_set_stat_awb_cfg(struct isp_state *isp, const struct cisp_lite_stat_awb_cfg *awb_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = awb_cfg->enabled ?
        (top_en |  TOP_ISP_EN_MASK_STAT_AWB) :
        (top_en & ~TOP_ISP_EN_MASK_STAT_AWB) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(awb_cfg->rect); i ++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AWB_RECT) + i * 2, awb_cfg->rect[i]);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->min_val); i ++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AWB_MIN_VAL) + i * 2, awb_cfg->min_val[i]);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->max_val); i ++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AWB_MAX_VAL) + i * 2, awb_cfg->max_val[i]);
    }
    dev_info(isp->dev, "CFG_AWB %s rect [%u,%u,%u,%u] R [%u,%u] G [%u,%u], B [%u,%u]",
            awb_cfg->enabled ? "enable" : "disable",
            awb_cfg->rect[0], awb_cfg->rect[1], awb_cfg->rect[2], awb_cfg->rect[3],
            awb_cfg->min_val[0], awb_cfg->max_val[0],
            awb_cfg->min_val[1], awb_cfg->max_val[1],
            awb_cfg->min_val[2], awb_cfg->max_val[2]);
    return 0;
}

static int isp_get_stat_af_cfg(struct isp_state *isp, struct cisp_lite_stat_af_cfg *af_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    af_cfg->enabled = !!(top_en & TOP_ISP_EN_MASK_STAT_AF);
    for (i = 0; i < ARRAY_SIZE(af_cfg->rect); i ++) {
        af_cfg->rect[i] = isp_read16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AF_RECT) + i * 2);
    }
    af_cfg->threshold = isp_read8(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AF_THRESHOLD));
    return 0;
}

static int isp_set_stat_af_cfg(struct isp_state *isp, const struct cisp_lite_stat_af_cfg *af_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE));
    top_en = af_cfg->enabled ?
        (top_en |  TOP_ISP_EN_MASK_STAT_AF) :
        (top_en & ~TOP_ISP_EN_MASK_STAT_AF) ;
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_ENABLE), top_en);
    for (i = 0; i < ARRAY_SIZE(af_cfg->rect); i ++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AF_RECT) + i * 2, af_cfg->rect[i]);
    }
    isp_write8(isp, ISP_CFG_ADDR(TOP_CFG_STAT_AF_THRESHOLD), af_cfg->threshold);
    dev_info(isp->dev, "CFG_AF %s rect [%u,%u,%u,%u] threshold %u",
            af_cfg->enabled ? "enable" : "disable",
            af_cfg->rect[0], af_cfg->rect[1], af_cfg->rect[2], af_cfg->rect[3],
            af_cfg->threshold);
    return 0;
}

static int isp_get_stat_ae_result(struct isp_state *isp, struct cisp_lite_stat_ae_result *ae_result)
{
    u32 i;
    for (i = 0; i < ARRAY_SIZE(ae_result->cnt); i++) {
        ae_result->cnt[i]  = isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AE_OUT_CNT) + i * 8);
        ae_result->cnt[i] |= (u64)isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AE_OUT_CNT) + i * 8 + 4) << 32;
    }
    for (i = 0; i < ARRAY_SIZE(ae_result->sum); i++) {
        ae_result->sum[i]  = isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AE_OUT_SUM) + i * 8);
        ae_result->sum[i] |= (u64)isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AE_OUT_SUM) + i * 8 + 4) << 32;
    }
    for (i = 0; i < ARRAY_SIZE(ae_result->hist); i++) {
        ae_result->hist[i]  = isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_HIST_BASE + i * 8);
        ae_result->hist[i] |= (u64)isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_HIST_BASE + i * 8 + 4) << 32;
    }
    return 0;
}

static int isp_get_stat_awb_result(struct isp_state *isp, struct cisp_lite_stat_awb_result *awb_result)
{
    u32 i;
    for (i = 0; i < ARRAY_SIZE(awb_result->cnt); i++) {
        awb_result->cnt[i]  = isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AWB_OUT_CNT) + i * 8);
        awb_result->cnt[i] |= (u64)isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AWB_OUT_CNT) + i * 8 + 4) << 32;
    }
    for (i = 0; i < ARRAY_SIZE(awb_result->sum); i++) {
        awb_result->sum[i]  = isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AWB_OUT_SUM) + i * 8);
        awb_result->sum[i] |= (u64)isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AWB_OUT_SUM) + i * 8 + 4) << 32;
    }
    return 0;
}

static int isp_get_stat_af_result(struct isp_state *isp, struct cisp_lite_stat_af_result *af_result)
{
    u32 i;
    for (i = 0; i < ARRAY_SIZE(af_result->fv); i++) {
        af_result->fv[i]  = isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AF_OUT_FV) + i * 8);
        af_result->fv[i] |= (u64)isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AF_OUT_FV) + i * 8 + 4) << 32;
    }
    for (i = 0; i < ARRAY_SIZE(af_result->cnt); i++) {
        af_result->cnt[i]  = isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AF_OUT_CNT) + i * 8);
        af_result->cnt[i] |= (u64)isp_read32(isp, STAT_OUT_ADDR(TOP_STAT_AF_OUT_CNT) + i * 8 + 4) << 32;
    }
    return 0;
}

static int isp_set_vip_enable(struct isp_state *isp, u32 enable)
{
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_ENABLE), enable);
    return 0;
}

static int isp_set_crop_rect(struct isp_state *isp, const u16 rect[4])
{
    u32 i;
    for (i = 0; i < 4; i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_CROP_RECT) + i * 2, rect[i]);
    }
    return 0;
}

static int isp_set_dscale_resolution(struct isp_state *isp, u16 out_width, u16 out_height)
{
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_DSCALE_RESOLUTION),
            ((u32)out_height << 16) | out_width);
    return 0;
}

static int isp_set_osd(struct isp_state *isp, const u8 *bitmap, unsigned size, const u16 rect[4], u32 color_fg, unsigned color_bg, unsigned blend)
{
    u32 i;
    for (i = 0; i < size; i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_OSD_RAM_BASE + i, bitmap[i]);
    }
    for (i = 0; i < 4; i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_OSD_RECT) + i * 2, rect[i]);
    }
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_OSD_COLOR_FG), color_fg);
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_OSD_COLOR_BG), color_bg);
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_OSD_BLEND), blend);
    return 0;
}

// static int isp_set_yuv444to422_mode(struct isp_state *isp, const u8 mode)
// {
//     isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP0_YUV444TO422_MODE), mode & 3);
//     return 0;
// }

static int isp_set_vip_enable_1(struct isp_state *isp, u32 enable)
{
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_ENABLE), enable);
    return 0;
}

static int isp_set_crop_rect_1(struct isp_state *isp, const u16 rect[4])
{
    u32 i;
    for (i = 0; i < 4; i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_CROP_RECT) + i * 2, rect[i]);
    }
    return 0;
}

static int isp_set_dscale_resolution_1(struct isp_state *isp, u16 out_width, u16 out_height)
{
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_DSCALE_RESOLUTION),
            ((u32)out_height << 16) | out_width);
    return 0;
}

static int isp_set_osd_1(struct isp_state *isp, const u8 *bitmap, unsigned size, const u16 rect[4], u32 color_fg, unsigned color_bg, unsigned blend)
{
    u32 i;
    for (i = 0; i < size; i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_OSD_RAM_1_BASE + i, bitmap[i]);
    }
    for (i = 0; i < 4; i++) {
        isp_write16(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_OSD_RECT) + i * 2, rect[i]);
    }
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_OSD_COLOR_FG), color_fg);
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_OSD_COLOR_BG), color_bg);
    isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_OSD_BLEND), blend);
    return 0;
}

// static int isp_set_yuv444to422_mode_1(struct isp_state *isp, const u8 mode)
// {
//     isp_write32(isp, ISP_CFG_ADDR(TOP_CFG_VIP1_YUV444TO422_MODE), mode & 3);
//     return 0;
// }

static int isp_power_on(struct isp_state *isp)
{
    struct device *dev = isp->dev;
    int ret;
    dev_info(dev, "CISP power on");

    ret = clk_prepare_enable(isp->ap_clk);
    if (ret < 0) {
        dev_err(dev, "clk prepare enable failed");
        return ret;
    }

    if (isp->rst_gpio) {
        gpiod_set_value_cansleep(isp->rst_gpio, 0);
        udelay(1);
    }

    return 0;
}

static int isp_power_off(struct isp_state *isp)
{
    struct device *dev = isp->dev;
    dev_info(dev, "CISP power off");

    if (isp->rst_gpio) {
        gpiod_set_value_cansleep(isp->rst_gpio, 1);
    }
    clk_disable_unprepare(isp->ap_clk);

    return 0;
}

//////////////////////////////////////////////////////////
// isp default params

static struct cisp_lite_dpc cfg_dpc = {
    .enabled = 0,
    .threshold = 1024
};
static struct cisp_lite_dpc cfg_dpc_s = {
    .enabled = 0,
    .threshold = 1024
};
static struct cisp_lite_blc cfg_blc = {
    .enabled = 0,
    .black_val = {160,160,160,160},
    .mul_coeff = {266,266,266,266}
};
static struct cisp_lite_blc cfg_blc_s = {
    .enabled = 0,
    .black_val = {160,160,160,160},
    .mul_coeff = {266,266,266,266}
};
static struct cisp_lite_hdr cfg_hdr = {
    .enabled = 0,
    .ratio = 4096,       /* U8.8, 16x */
    .th_lo = 3400,
    .th_hi = 3800,
    .sat_th = 3800,
    .noise_th = 32,
    .motion_th = 8192
};
static struct cisp_lite_bnr cfg_bnr = {
    .enabled = 0,
    /* sigma_s=3, 9x9 gaussian subsampled to 5x5 / 4x4, U5 */
    .spatial_weight_kernel_1 = {
        5,10,13,10,5,
        10,20,25,20,10,
        13,25,31,25,13,
        10,20,25,20,10,
        5,10,13,10,5
    },
    .spatial_weight_kernel_2 = {
        11,18,18,11,
        18,28,28,18,
        18,28,28,18,
        11,18,18,11
    },
    /* sigma_r=8, U5; remaining entries stay 0 */
    .range_weight_table = {
        31,31,30,29,27,25,23,21,19,16,14,12,10,8,7,5,4,3,2,2,1,1,1
    }
};
static struct cisp_lite_dgain cfg_dgain = {
    .enabled = 0,
    .gain = 0x100
};
static struct cisp_lite_lsc cfg_lsc = {
    .enabled = 0,
    .grid_width = (4096 + 8) / 16,
    .grid_height = (4096 + 6) / 12,
    .grid_width_mul = 1,
    .grid_width_rshift = 7,
    .grid_height_mul = 3,
    .grid_height_rshift = 9,
    .grid_gain_table = {
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256
    }
};
static struct cisp_lite_demosaic cfg_demosaic = {
    .enabled = 1
};
static struct cisp_lite_wb cfg_wb = {
    .enabled = 0,
    .gain = {363,0x100,363}
};
static struct cisp_lite_ccm cfg_ccm = {
    .enabled = 0,
    .matrix = {416,-160,0,-48,336,-32,16,-192,432},
};
static struct cisp_lite_drc cfg_drc = {
    .enabled = 0,
    .lut_table = {
        0,13,22,29,37,45,52,60,66,73,76,78,81,83,85,88,
        90,91,93,95,97,98,100,102,103,105,106,107,109,110,110,111,
        113,114,116,117,119,120,121,123,124,126,127,129,129,130,132,133,
        133,135,137,138,138,140,141,141,143,143,145,146,146,148,148,149,
        149,151,153,153,154,154,156,156,158,158,158,159,159,161,161,163,
        163,165,165,166,166,166,168,168,170,170,170,172,172,172,173,173,
        175,175,175,177,177,177,179,179,179,181,181,181,182,182,182,184,
        184,184,186,186,186,188,188,188,190,190,190,190,192,192,192,194,
        194,194,194,196,196,196,197,197,197,197,199,199,199,199,201,201,
        201,201,203,203,203,203,205,205,205,205,207,207,207,207,207,209,
        209,209,209,211,211,211,211,211,213,213,213,213,215,215,215,215,
        215,217,217,217,217,217,219,219,219,219,219,221,221,221,221,221,
        221,223,223,223,223,225,225,225,225,227,227,227,229,229,229,229,
        231,231,231,231,234,234,234,234,236,236,236,236,238,238,238,238,
        240,240,240,240,242,242,242,242,244,244,244,244,246,246,246,246,
        248,248,248,248,248,251,251,251,251,253,253,253,253,253,255,255
    }
};
static struct cisp_lite_gamma cfg_gamma = {
    .enabled = 0,
    .lut_table = {
        0,2,4,6,7,9,11,12,14,15,17,18,19,21,22,24,25,26,27,29,30,31,33,34,35,36,38,39,40,41,42,44,45,46,47,48,49,51,52,53,54,55,56,57,58,60,61,62,63,64,65,66,67,68,69,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,131,132,133,134,135,136,137,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,151,152,153,154,155,156,157,158,159,160,161,162,162,163,164,165,166,167,168,169,170,171,172,172,173,174,175,176,177,178,179,180,180,181,182,183,184,185,186,187,188,188,189,190,191,192,193,194,195,196,196,197,198,199,200,201,202,203,203,204,205,206,207,208,209,209,210,211,212,213,214,215,216,216,217,218,219,220,221,222,222,223,224,225,226,227,228,228,229,230,231,232,233,233,234,235,236,237,238,239,239,240,241,242,243,244,244,245,246,247,248,249,249,250,251,252,253,254,255,
        0,2,4,6,7,9,11,12,14,15,17,18,19,21,22,24,25,26,27,29,30,31,33,34,35,36,38,39,40,41,42,44,45,46,47,48,49,51,52,53,54,55,56,57,58,60,61,62,63,64,65,66,67,68,69,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,131,132,133,134,135,136,137,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,151,152,153,154,155,156,157,158,159,160,161,162,162,163,164,165,166,167,168,169,170,171,172,172,173,174,175,176,177,178,179,180,180,181,182,183,184,185,186,187,188,188,189,190,191,192,193,194,195,196,196,197,198,199,200,201,202,203,203,204,205,206,207,208,209,209,210,211,212,213,214,215,216,216,217,218,219,220,221,222,222,223,224,225,226,227,228,228,229,230,231,232,233,233,234,235,236,237,238,239,239,240,241,242,243,244,244,245,246,247,248,249,249,250,251,252,253,254,255,
        0,2,4,6,7,9,11,12,14,15,17,18,19,21,22,24,25,26,27,29,30,31,33,34,35,36,38,39,40,41,42,44,45,46,47,48,49,51,52,53,54,55,56,57,58,60,61,62,63,64,65,66,67,68,69,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,131,132,133,134,135,136,137,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,151,152,153,154,155,156,157,158,159,160,161,162,162,163,164,165,166,167,168,169,170,171,172,172,173,174,175,176,177,178,179,180,180,181,182,183,184,185,186,187,188,188,189,190,191,192,193,194,195,196,196,197,198,199,200,201,202,203,203,204,205,206,207,208,209,209,210,211,212,213,214,215,216,216,217,218,219,220,221,222,222,223,224,225,226,227,228,228,229,230,231,232,233,233,234,235,236,237,238,239,239,240,241,242,243,244,244,245,246,247,248,249,249,250,251,252,253,254,255
    }
};
static struct cisp_lite_csc cfg_csc = {
    .enabled = 1
};
static struct cisp_lite_yuvnr cfg_yuvnr = {
    .enabled = 0,
    .spatial_weight_kernel = {28,29,29,30,29,29,28,29,30,30,30,30,30,29,29,30,31,31,31,30,29,30,30,31,31,31,30,30,29,30,31,31,31,30,29,29,30,30,30,30,30,29,28,29,29,30,29,29,28},
    .range_weight_table = {
        31,31,31,31,31,31,25,25,25,25,25,25,20,20,20,20,
        20,20,16,16,16,16,16,16,12,12,12,12,12,12, 8, 8,
         8, 8, 8, 8, 5, 5, 5, 5, 5, 5, 3, 3, 3, 3, 3, 3,
         1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    .cnr_nr_level = 4
};
static struct cisp_lite_tdn cfg_tdn = {
    .enabled = 0,
    .sad3 = 1,
    .sad_shift = 3,
    .chroma = 1,
    /* still_floor=32, motion_clip=24: d>=24 -> 255 */
    .alpha_lut = {
        32,41,50,59,69,78,87,97,106,115,124,134,143,152,162,171,
        180,189,199,208,217,227,236,245,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255
    }
};
static struct cisp_lite_ee cfg_ee = {
    .enabled = 0,
    .strength = 30
};
static struct cisp_lite_stat_ae_cfg cfg_stat_ae = {
    .enabled = 1,
    .rect = {0, 0, 4096, 4096}
};
static struct cisp_lite_stat_awb_cfg cfg_stat_awb = {
    .enabled = 1,
    .rect = {0, 0, 4096, 4096},
    .min_val = {0, 0, 0},
    .max_val = {65535, 65535, 65535}
};
static struct cisp_lite_stat_af_cfg cfg_stat_af = {
    .enabled = 1,
    .rect = {0, 0, 4096, 4096},
    .threshold = 0
};

// init default params
static int isp_hw_init_default(struct isp_state *isp)
{
    isp_enable_auto_restart(isp, 1);
    isp_set_dpc(isp, &cfg_dpc);
    isp_set_dpc_s(isp, &cfg_dpc_s);
    isp_set_blc(isp, &cfg_blc);
    isp_set_blc_s(isp, &cfg_blc_s);
    isp_set_hdr(isp, &cfg_hdr);
    isp_set_bnr(isp, &cfg_bnr);
    isp_set_dgain(isp, &cfg_dgain);
    isp_set_lsc(isp, &cfg_lsc);
    isp_set_demosaic(isp, &cfg_demosaic);
    isp_set_wb(isp, &cfg_wb);
    isp_set_ccm(isp, &cfg_ccm);
    isp_set_drc(isp, &cfg_drc);
    isp_set_gamma(isp, &cfg_gamma);
    isp_set_csc(isp, &cfg_csc);
    isp_set_yuvnr(isp, &cfg_yuvnr);
    isp_set_tdn(isp, &cfg_tdn);
    isp_set_ee(isp, &cfg_ee);
    isp_set_stat_ae_cfg(isp, &cfg_stat_ae);
    isp_set_stat_awb_cfg(isp, &cfg_stat_awb);
    isp_set_stat_af_cfg(isp, &cfg_stat_af);
    return 0;
}

/////////////////////////////////////////////////////////////////////////////
// ISP config ctrls

static int isp_config_g_volatile_ctrl(struct v4l2_ctrl *ctrl)
{
    struct isp_state *isp = container_of(ctrl->handler, struct isp_state, config_ctrls);
    int ret = 0;

    switch (ctrl->id) {
    case V4L2_CID_USER_CISP_LITE_TRIGGER:
        {
            struct cisp_lite_trigger *trig = (struct cisp_lite_trigger*)ctrl->p_new.p_u8;
            trig->auto_start = isp_is_auto_restart(isp);
            trig->force_start = 0;
        }
        break;
    case V4L2_CID_USER_CISP_LITE_TOP:
        ret = isp_get_top(isp, (struct cisp_lite_top*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DPC:
        ret = isp_get_dpc(isp, (struct cisp_lite_dpc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DPC_S:
        ret = isp_get_dpc_s(isp, (struct cisp_lite_dpc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_BLC:
        ret = isp_get_blc(isp, (struct cisp_lite_blc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_BLC_S:
        ret = isp_get_blc_s(isp, (struct cisp_lite_blc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_HDR:
        ret = isp_get_hdr(isp, (struct cisp_lite_hdr*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_BNR:
        ret = isp_get_bnr(isp, (struct cisp_lite_bnr*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DGAIN:
        ret = isp_get_dgain(isp, (struct cisp_lite_dgain*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_LSC:
        ret = isp_get_lsc(isp, (struct cisp_lite_lsc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DEMOSAIC:
        ret = isp_get_demosaic(isp, (struct cisp_lite_demosaic*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_WB:
        ret = isp_get_wb(isp, (struct cisp_lite_wb*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_CCM:
        ret = isp_get_ccm(isp, (struct cisp_lite_ccm*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DRC:
        ret = isp_get_drc(isp, (struct cisp_lite_drc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_GAMMA:
        ret = isp_get_gamma(isp, (struct cisp_lite_gamma*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_CSC:
        ret = isp_get_csc(isp, (struct cisp_lite_csc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_YUVNR:
        ret = isp_get_yuvnr(isp, (struct cisp_lite_yuvnr*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_TDN:
        ret = isp_get_tdn(isp, (struct cisp_lite_tdn*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_EE:
        ret = isp_get_ee(isp, (struct cisp_lite_ee*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_STAT_AE_CFG:
        ret = isp_get_stat_ae_cfg(isp, (struct cisp_lite_stat_ae_cfg*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_STAT_AWB_CFG:
        ret = isp_get_stat_awb_cfg(isp, (struct cisp_lite_stat_awb_cfg*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_STAT_AF_CFG:
        ret = isp_get_stat_af_cfg(isp, (struct cisp_lite_stat_af_cfg*)ctrl->p_new.p_u8);
        break;
    default:
        dev_err(isp->dev, "Unrecognised control\n");
        ret = -EINVAL;
    }

    if (ret) {
        dev_err(isp->dev, "%s: Failed getting ctrl \"%s\" (%08x), err %d\n",
             __func__, ctrl->name, ctrl->id, ret);
        ret = -EIO;
    }

    return ret;
}

static void isp_stop_stream(struct isp_state *isp);

static int isp_config_s_ctrl(struct v4l2_ctrl *ctrl)
{
    struct isp_state *isp = container_of(ctrl->handler, struct isp_state, config_ctrls);
    int ret = 0;

    dev_dbg(isp->dev, "isp ctrl \"%s\" (%08x)\n", ctrl->name, ctrl->id);

    if (0 == isp_is_idle(isp)) {
        dev_err(isp->dev, "ISP is running, can not ctrl \"%s\" (%08x)\n",
             ctrl->name, ctrl->id);
        return -EIO;
    }

    switch (ctrl->id) {
    case V4L2_CID_USER_CISP_LITE_TRIGGER:
        {
            struct cisp_lite_trigger *trig = (struct cisp_lite_trigger*)ctrl->p_new.p_u8;
            isp_enable_auto_restart(isp, trig->auto_start);
            if (trig->force_start) {
                isp_start(isp);
            }
        }
        break;
    case V4L2_CID_USER_CISP_LITE_TOP:
        ret = isp_set_top(isp, (struct cisp_lite_top*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DPC:
        ret = isp_set_dpc(isp, (struct cisp_lite_dpc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DPC_S:
        ret = isp_set_dpc_s(isp, (struct cisp_lite_dpc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_BLC:
        ret = isp_set_blc(isp, (struct cisp_lite_blc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_BLC_S:
        ret = isp_set_blc_s(isp, (struct cisp_lite_blc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_HDR:
        ret = isp_set_hdr(isp, (struct cisp_lite_hdr*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_BNR:
        ret = isp_set_bnr(isp, (struct cisp_lite_bnr*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DGAIN:
        ret = isp_set_dgain(isp, (struct cisp_lite_dgain*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_LSC:
        ret = isp_set_lsc(isp, (struct cisp_lite_lsc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DEMOSAIC:
        ret = isp_set_demosaic(isp, (struct cisp_lite_demosaic*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_WB:
        ret = isp_set_wb(isp, (struct cisp_lite_wb*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_CCM:
        ret = isp_set_ccm(isp, (struct cisp_lite_ccm*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_DRC:
        ret = isp_set_drc(isp, (struct cisp_lite_drc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_GAMMA:
        ret = isp_set_gamma(isp, (struct cisp_lite_gamma*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_CSC:
        ret = isp_set_csc(isp, (struct cisp_lite_csc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_YUVNR:
        ret = isp_set_yuvnr(isp, (struct cisp_lite_yuvnr*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_TDN:
        ret = isp_set_tdn(isp, (struct cisp_lite_tdn*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_EE:
        ret = isp_set_ee(isp, (struct cisp_lite_ee*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_STAT_AE_CFG:
        ret = isp_set_stat_ae_cfg(isp, (struct cisp_lite_stat_ae_cfg*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_STAT_AWB_CFG:
        ret = isp_set_stat_awb_cfg(isp, (struct cisp_lite_stat_awb_cfg*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_STAT_AF_CFG:
        ret = isp_set_stat_af_cfg(isp, (struct cisp_lite_stat_af_cfg*)ctrl->p_new.p_u8);
        break;
    default:
        dev_err(isp->dev, "Unrecognised control\n");
        ret = -EINVAL;
    }

    if (ret) {
        dev_err(isp->dev, "%s: Failed setting ctrl \"%s\" (%08x), err %d\n",
             __func__, ctrl->name, ctrl->id, ret);
        ret = -EIO;
    }

    return ret;
}

static const struct v4l2_ctrl_ops isp_config_ctrl_ops = {
    .g_volatile_ctrl = isp_config_g_volatile_ctrl,
    .s_ctrl = isp_config_s_ctrl,
};

struct isp_config_custom_ctrl {
    const char *name;
    u32 id;
    u32 size;
    u32 flags;
};

static const struct isp_config_custom_ctrl custom_ctrls[] = {
    {
        .name    = "Trigger",
        .id    = V4L2_CID_USER_CISP_LITE_TRIGGER,
        .size    = sizeof(struct cisp_lite_trigger),
        .flags  = V4L2_CTRL_FLAG_EXECUTE_ON_WRITE
    }, {
        .name    = "Top_enable",
        .id    = V4L2_CID_USER_CISP_LITE_TOP,
        .size    = sizeof(struct cisp_lite_top),
        .flags  = 0
    }, {
        .name    = "DPC",
        .id    = V4L2_CID_USER_CISP_LITE_DPC,
        .size    = sizeof(struct cisp_lite_dpc),
        .flags  = 0
    }, {
        .name    = "DPC_S",
        .id    = V4L2_CID_USER_CISP_LITE_DPC_S,
        .size    = sizeof(struct cisp_lite_dpc),
        .flags  = 0
    }, {
        .name    = "BLC",
        .id    = V4L2_CID_USER_CISP_LITE_BLC,
        .size    = sizeof(struct cisp_lite_blc),
        .flags  = 0
    }, {
        .name    = "BLC_S",
        .id    = V4L2_CID_USER_CISP_LITE_BLC_S,
        .size    = sizeof(struct cisp_lite_blc),
        .flags  = 0
    }, {
        .name    = "HDR",
        .id    = V4L2_CID_USER_CISP_LITE_HDR,
        .size    = sizeof(struct cisp_lite_hdr),
        .flags  = 0
    }, {
        .name    = "BNR",
        .id    = V4L2_CID_USER_CISP_LITE_BNR,
        .size    = sizeof(struct cisp_lite_bnr),
        .flags  = 0
    }, {
        .name    = "DGAIN",
        .id    = V4L2_CID_USER_CISP_LITE_DGAIN,
        .size    = sizeof(struct cisp_lite_dgain),
        .flags  = 0
    }, {
        .name    = "LSC",
        .id    = V4L2_CID_USER_CISP_LITE_LSC,
        .size    = sizeof(struct cisp_lite_lsc),
    }, {
        .name    = "Demosaic",
        .id    = V4L2_CID_USER_CISP_LITE_DEMOSAIC,
        .size    = sizeof(struct cisp_lite_demosaic),
        .flags  = 0
    }, {
        .name    = "WB",
        .id    = V4L2_CID_USER_CISP_LITE_WB,
        .size    = sizeof(struct cisp_lite_wb),
        .flags  = 0
    }, {
        .name    = "CCM",
        .id    = V4L2_CID_USER_CISP_LITE_CCM,
        .size    = sizeof(struct cisp_lite_ccm),
        .flags  = 0
    }, {
        .name    = "DRC",
        .id    = V4L2_CID_USER_CISP_LITE_DRC,
        .size    = sizeof(struct cisp_lite_drc),
        .flags  = 0
    }, {
        .name    = "Gamma",
        .id    = V4L2_CID_USER_CISP_LITE_GAMMA,
        .size    = sizeof(struct cisp_lite_gamma),
        .flags  = 0
    }, {
        .name    = "CSC",
        .id    = V4L2_CID_USER_CISP_LITE_CSC,
        .size    = sizeof(struct cisp_lite_csc),
        .flags  = 0
    }, {
        .name    = "YUVNR",
        .id    = V4L2_CID_USER_CISP_LITE_YUVNR,
        .size    = sizeof(struct cisp_lite_yuvnr),
        .flags  = 0
    }, {
        .name    = "TDN",
        .id    = V4L2_CID_USER_CISP_LITE_TDN,
        .size    = sizeof(struct cisp_lite_tdn),
        .flags  = 0
    }, {
        .name    = "EE",
        .id    = V4L2_CID_USER_CISP_LITE_EE,
        .size    = sizeof(struct cisp_lite_ee),
        .flags  = 0
    }, {
        .name    = "AE_CFG",
        .id    = V4L2_CID_USER_CISP_LITE_STAT_AE_CFG,
        .size    = sizeof(struct cisp_lite_stat_ae_cfg),
        .flags  = 0
    }, {
        .name    = "AWB_CFG",
        .id    = V4L2_CID_USER_CISP_LITE_STAT_AWB_CFG,
        .size    = sizeof(struct cisp_lite_stat_awb_cfg),
        .flags  = 0
    }, {
        .name    = "AF_CFG",
        .id    = V4L2_CID_USER_CISP_LITE_STAT_AF_CFG,
        .size    = sizeof(struct cisp_lite_stat_af_cfg),
        .flags  = 0
    }
};

static int isp_config_init_ctrl_handler(struct isp_state *isp)
{
    struct v4l2_ctrl_handler *ctrl_handler = &isp->config_ctrls;
    int ret;
    unsigned int i;

    /* Use this ctrl template to assign custom ISP ctrls. */
    struct v4l2_ctrl_config ctrl_template = {
        .ops        = &isp_config_ctrl_ops,
        .type        = V4L2_CTRL_TYPE_U8,
        .def        = 0,
        .min        = 0x00,
        .max        = 0xff,
        .step        = 1,
    };

    /* 3 standard controls, and an array of custom controls */
    ret = v4l2_ctrl_handler_init(ctrl_handler, ARRAY_SIZE(custom_ctrls));
    if (ret) {
        dev_err(isp->dev, "ctrl_handler init failed (%d)", ret);
        return ret;
    }

    for (i = 0; i < ARRAY_SIZE(custom_ctrls); i++) {
        ctrl_template.name = custom_ctrls[i].name;
        ctrl_template.id = custom_ctrls[i].id;
        ctrl_template.dims[0] = custom_ctrls[i].size;
        ctrl_template.flags = custom_ctrls[i].flags; //XXX | V4L2_CTRL_FLAG_EXECUTE_ON_WRITE;
        v4l2_ctrl_new_custom(ctrl_handler, &ctrl_template, NULL);
    }

    if (ctrl_handler->error) {
        ret = ctrl_handler->error;
        dev_err(isp->dev, "controls init failed (%d)", ret);
        v4l2_ctrl_handler_free(ctrl_handler);
        return ret;
    }

    return 0;
}

/////////////////////////////////////////////////////////////////////////////
// ISP statistics meta node

#define ISP_STAT_REQ_BUFS_MIN 2
#define ISP_STAT_REQ_BUFS_MAX 8

static int isp_stat_enum_fmt_meta_cap(struct file *file, void *priv,
                      struct v4l2_fmtdesc *f)
{
    struct video_device *video = video_devdata(file);
    //struct isp_stat_node *node = video_get_drvdata(video);

    if (f->index > 0 || f->type != video->queue->type)
        return -EINVAL;

    f->pixelformat = V4L2_META_FMT_CISP_LITE_STAT;
    return 0;
}

static int isp_stat_g_fmt_meta_cap(struct file *file, void *priv,
                       struct v4l2_format *f)
{
    struct video_device *video = video_devdata(file);
    //struct isp_stat_node *node = video_get_drvdata(video);
    struct v4l2_meta_format *meta = &f->fmt.meta;

    if (f->type != video->queue->type)
        return -EINVAL;

    memset(meta, 0, sizeof(*meta));
    meta->dataformat = V4L2_META_FMT_CISP_LITE_STAT;
    meta->buffersize = sizeof(struct cisp_lite_stat_result);

    return 0;
}

static int isp_stat_querycap(struct file *file,
                 void *priv, struct v4l2_capability *cap)
{
    struct video_device *vdev = video_devdata(file);

    strscpy(cap->driver, ISP_DRIVER_NAME, sizeof(cap->driver));
    strscpy(cap->card, vdev->name, sizeof(cap->card));
    strscpy(cap->bus_info, ISP_BUS_NAME, sizeof(cap->bus_info));

    return 0;
}

/* ISP video device IOCTLs */
static const struct v4l2_ioctl_ops isp_stat_ioctl = {
    .vidioc_reqbufs = vb2_ioctl_reqbufs,
    .vidioc_querybuf = vb2_ioctl_querybuf,
    .vidioc_create_bufs = vb2_ioctl_create_bufs,
    .vidioc_qbuf = vb2_ioctl_qbuf,
    .vidioc_dqbuf = vb2_ioctl_dqbuf,
    .vidioc_prepare_buf = vb2_ioctl_prepare_buf,
    .vidioc_expbuf = vb2_ioctl_expbuf,
    .vidioc_streamon = vb2_ioctl_streamon,
    .vidioc_streamoff = vb2_ioctl_streamoff,
    .vidioc_enum_fmt_meta_cap = isp_stat_enum_fmt_meta_cap,
    .vidioc_g_fmt_meta_cap = isp_stat_g_fmt_meta_cap,
    .vidioc_s_fmt_meta_cap = isp_stat_g_fmt_meta_cap,
    .vidioc_try_fmt_meta_cap = isp_stat_g_fmt_meta_cap,
    .vidioc_querycap = isp_stat_querycap,
    .vidioc_subscribe_event = v4l2_ctrl_subscribe_event,
    .vidioc_unsubscribe_event = v4l2_event_unsubscribe,
};

static const struct v4l2_file_operations isp_stat_fops = {
    .mmap = vb2_fop_mmap,
    .unlocked_ioctl = video_ioctl2,
    .poll = vb2_fop_poll,
    .open = v4l2_fh_open,
    .release = vb2_fop_release
};

static int isp_stat_vb2_queue_setup(struct vb2_queue *vq,
                    unsigned int *num_buffers,
                    unsigned int *num_planes,
                    unsigned int sizes[],
                    struct device *alloc_devs[])
{
    *num_planes = 1;

    *num_buffers = clamp_t(u32, *num_buffers, ISP_STAT_REQ_BUFS_MIN, ISP_STAT_REQ_BUFS_MAX);

    sizes[0] = sizeof(struct cisp_lite_stat_result);

    return 0;
}

static void isp_stat_vb2_buf_queue(struct vb2_buffer *vb)
{
    struct vb2_v4l2_buffer *vbuf = to_vb2_v4l2_buffer(vb);
    struct isp_stat_buffer *buffer =
        container_of(vbuf, struct isp_stat_buffer, vb);
    struct vb2_queue *vq = vb->vb2_queue;
    struct isp_stat_node *node = vq->drv_priv;


    spin_lock_irq(&node->lock);
    list_add_tail(&buffer->list_node, &node->buf_list);
    spin_unlock_irq(&node->lock);
}

static int isp_stat_vb2_buf_prepare(struct vb2_buffer *vb)
{
    if (vb2_plane_size(vb, 0) < sizeof(struct cisp_lite_stat_result))
        return -EINVAL;

    vb2_set_plane_payload(vb, 0, sizeof(struct cisp_lite_stat_result));

    return 0;
}

static void isp_stat_vb2_stop_streaming(struct vb2_queue *vq)
{
    struct isp_stat_node *node = vq->drv_priv;
    struct isp_stat_buffer *buffer;
    unsigned int i;

    spin_lock_irq(&node->lock);
    for (i = 0; i < ISP_STAT_REQ_BUFS_MAX; i++) {
        if (list_empty(&node->buf_list))
            break;
        buffer = list_first_entry(&node->buf_list, struct isp_stat_buffer, list_node);
        list_del(&buffer->list_node);
        vb2_buffer_done(&buffer->vb.vb2_buf, VB2_BUF_STATE_ERROR);
    }
    spin_unlock_irq(&node->lock);
}

static const struct vb2_ops isp_stat_vb2_ops = {
    .queue_setup = isp_stat_vb2_queue_setup,
    .buf_queue = isp_stat_vb2_buf_queue,
    .buf_prepare = isp_stat_vb2_buf_prepare,
    .wait_prepare = vb2_ops_wait_prepare,
    .wait_finish = vb2_ops_wait_finish,
    .stop_streaming = isp_stat_vb2_stop_streaming,
};

static int isp_stat_init_vb2_queue(struct isp_stat_node *node)
{
    struct vb2_queue *q = &node->queue;
    q->type = V4L2_BUF_TYPE_META_CAPTURE;
    q->io_modes = VB2_MMAP | VB2_USERPTR | VB2_DMABUF;
    q->drv_priv = node;
    q->ops = &isp_stat_vb2_ops;
    q->mem_ops = &vb2_vmalloc_memops;
    q->buf_struct_size = sizeof(struct isp_stat_buffer);
    q->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
    q->lock = &node->vlock;

    return vb2_queue_init(q);
}

static void isp_stat_send_measurement(struct isp_stat_node *node)
{
    struct isp_state *isp = container_of(node, struct isp_state, stat_node);
    struct isp_stat_buffer *buffer = NULL;
    unsigned int frame_sequence = isp->frame_sequence;
    u64 timestamp = ktime_get_ns();

    spin_lock(&node->lock);

    /* get one empty buffer */
    if (!list_empty(&node->buf_list)) {
        buffer = list_first_entry(&node->buf_list, struct isp_stat_buffer, list_node);
        list_del(&buffer->list_node);
    }

    if (buffer) {
        struct cisp_lite_stat_result *stat_result = NULL;
        stat_result = (struct cisp_lite_stat_result *)vb2_plane_vaddr(&buffer->vb.vb2_buf, 0);

        isp_get_stat_ae_result(isp, &stat_result->ae);
        isp_get_stat_awb_result(isp, &stat_result->awb);
        isp_get_stat_af_result(isp, &stat_result->af);

        vb2_set_plane_payload(&buffer->vb.vb2_buf, 0, sizeof(struct cisp_lite_stat_result));
        buffer->vb.sequence = frame_sequence;
        buffer->vb.vb2_buf.timestamp = timestamp;
        vb2_buffer_done(&buffer->vb.vb2_buf, VB2_BUF_STATE_DONE);
    }

    spin_unlock(&node->lock);
}

static int isp_stat_node_register(struct isp_state *isp, struct v4l2_device *v4l2_dev)
{
    struct isp_stat_node *node = &isp->stat_node;
    struct video_device *vdev = &node->vdev;
    int ret;

    mutex_init(&node->vlock);
    INIT_LIST_HEAD(&node->buf_list);
    spin_lock_init(&node->lock);

    //XXX
    strscpy(vdev->name, ISP_STAT_DEV_NAME, sizeof(vdev->name));

    video_set_drvdata(vdev, node);
    vdev->ioctl_ops = &isp_stat_ioctl;
    vdev->fops = &isp_stat_fops;
    vdev->release = video_device_release_empty;
    vdev->lock = &node->vlock;
    vdev->v4l2_dev = v4l2_dev; //XXX MUST BE SET
    vdev->ctrl_handler = &isp->config_ctrls; //XXX
    vdev->queue = &node->queue;
    vdev->device_caps = V4L2_CAP_META_CAPTURE | V4L2_CAP_STREAMING;
    vdev->vfl_dir =  VFL_DIR_RX;
    isp_stat_init_vb2_queue(node);
    video_set_drvdata(vdev, node);

    node->pad.flags = MEDIA_PAD_FL_SINK;
    ret = media_entity_pads_init(&vdev->entity, 1, &node->pad);
    if (ret)
        goto err_mutex_destroy;

    ret = video_register_device(vdev, VFL_TYPE_VIDEO, -1);
    if (ret) {
        dev_err(&vdev->dev,
            "failed to register %s, ret=%d\n", vdev->name, ret);
        goto err_cleanup_media_entity;
    }

    return 0;

err_cleanup_media_entity:
    media_entity_cleanup(&vdev->entity);
err_mutex_destroy:
    mutex_destroy(&node->vlock);
    return ret;
}

static void isp_stat_node_unregister(struct isp_state *isp)
{
    struct isp_stat_node *node = &isp->stat_node;
    struct video_device *vdev = &node->vdev;

    vb2_video_unregister_device(vdev);
    media_entity_cleanup(&vdev->entity);
    mutex_destroy(&node->vlock);
}

/////////////////////////////////////////////////////////////////////////////
// isp subdev

static int isp_log_status(struct v4l2_subdev *sd)
{
    struct isp_state *isp = to_ispstate(sd);
    struct device *dev = isp->dev;
    u32 width, height, bayer;

    mutex_lock(&isp->lock);

    bayer  = isp_get_bayer(isp);
    width  = isp_get_width(isp);
    height = isp_get_height(isp);
    dev_info(dev, "CISP Lite %u x %u Bayer %u, stat_result_size %lu",
            width, height, bayer, sizeof(struct cisp_lite_stat_result));

    mutex_unlock(&isp->lock);

    return 0;
}

static int isp_subscribe_event(struct v4l2_subdev *sd, struct v4l2_fh *fh, struct v4l2_event_subscription *sub)
{
    if (sub->type != V4L2_EVENT_FRAME_SYNC)
        return -EINVAL;

    /* V4L2_EVENT_FRAME_SYNC doesn't require an id, so zero should be set */
    if (sub->id != 0)
        return -EINVAL;

    return v4l2_event_subscribe(fh, sub, 0, NULL);
}

static const u8 osd_bitmap[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0xff, 0xf0, 0x00, 0xff, 0xe0, 0x00, 0x00, 0x0f, 0xfe, 0x00, 0x00, 0xff, 0xfc, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xe0, 0x00, 0x00, 0xff, 0xe0, 0x00, 0x00, 0xff, 0xff, 0xe0, 0x00, 0xff, 0xff, 0xc0, 0x00,
    0x07, 0xf7, 0xf0, 0x00, 0x3f, 0x80, 0x00, 0x00, 0x1f, 0xfe, 0x00, 0x00, 0x7f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x80, 0x00, 0x00, 0x3f, 0x80, 0x00, 0x00, 0xff, 0xff, 0xe0, 0x00, 0x3f, 0xff, 0xc0, 0x00,
    0x0f, 0x81, 0xf0, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x3c, 0x1e, 0x00, 0x00, 0x1e, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0xf0, 0xf0, 0xe0, 0x00, 0x1e, 0x01, 0xc0, 0x00,
    0x1f, 0x00, 0xf0, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x7c, 0x0e, 0x00, 0x00, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0xe0, 0xf0, 0x60, 0x00, 0x1e, 0x01, 0xc0, 0x00,
    0x3e, 0x00, 0x70, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x78, 0x06, 0x00, 0x00, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0xc0, 0xf0, 0x60, 0x00, 0x1e, 0x00, 0xc0, 0x00,
    0x3e, 0x00, 0x30, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x7c, 0x06, 0x00, 0x00, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00,
    0x7c, 0x00, 0x30, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x7e, 0x06, 0x00, 0x00, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x03, 0x00, 0x00,
    0x7c, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x3f, 0x80, 0x00, 0x00, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x07, 0x00, 0x00,
    0x7c, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x3f, 0xe0, 0x00, 0x00, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x0f, 0x00, 0x00,
    0xfc, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x1f, 0xf0, 0x00, 0x00, 0x1e, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1f, 0xff, 0x00, 0x00,
    0xf8, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x07, 0xfc, 0x00, 0x00, 0x1f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1f, 0xff, 0x00, 0x00,
    0xfc, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x03, 0xfe, 0x00, 0x00, 0x1f, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x07, 0x00, 0x00,
    0xfc, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x03, 0x00, 0x00,
    0x7c, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x80, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x03, 0x00, 0x00,
    0x7c, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x70, 0x1f, 0x80, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00,
    0x7e, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x70, 0x0f, 0x80, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x70, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00,
    0x3e, 0x00, 0x38, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x70, 0x07, 0x80, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x60, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x00, 0x70, 0x00,
    0x3f, 0x00, 0x70, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x78, 0x0f, 0x80, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0xe0, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x1e, 0x00, 0xe0, 0x00,
    0x1f, 0xc1, 0xf0, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x7c, 0x1f, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0x01, 0xe0, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x01, 0xf0, 0x00, 0x00, 0x1f, 0x01, 0xe0, 0x00,
    0x0f, 0xff, 0xc0, 0x00, 0x3f, 0x80, 0x00, 0x00, 0x7f, 0xfe, 0x00, 0x00, 0x7f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0xff, 0xc0, 0x00, 0x3f, 0x80, 0x00, 0x00, 0x03, 0xf8, 0x00, 0x00, 0x7f, 0xff, 0xc0, 0x00,
    0x03, 0xff, 0x80, 0x00, 0xff, 0xe0, 0x00, 0x00, 0x7f, 0xfc, 0x00, 0x00, 0xff, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xc0, 0x00, 0xff, 0xe0, 0x00, 0x00, 0x07, 0xfe, 0x00, 0x00, 0xff, 0xff, 0xc0, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xff, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xff, 0xff, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

/* Center-crop to output aspect, then dscale to exact out size (HW is downscale-only). */
static void isp_plan_vip_geom(u16 in_w, u16 in_h, u16 out_w, u16 out_h,
                  u32 *vip_en, u16 crop[4], u16 *ds_w, u16 *ds_h)
{
    u32 crop_w = in_w;
    u32 crop_h = in_h;

    crop[0] = 0;
    crop[1] = 0;
    crop[2] = in_w;
    crop[3] = in_h;
    *ds_w = out_w;
    *ds_h = out_h;

    if (out_w == 0 || out_h == 0 || (out_w >= in_w && out_h >= in_h)) {
        return;
    }

    if ((u32)in_w * out_h > (u32)in_h * out_w) {
        crop_h = in_h;
        crop_w = (u32)in_h * out_w / out_h;
    } else {
        crop_w = in_w;
        crop_h = (u32)in_w * out_h / out_w;
    }
    crop_w = crop_w / 4 * 4;
    if (crop_w < out_w) {
        crop_w = ((u32)out_w + 3) / 4 * 4;
    }
    if (crop_w > in_w) {
        crop_w = in_w / 4 * 4;
    }
    if (crop_h < out_h) {
        crop_h = out_h;
    }
    if (crop_h > in_h) {
        crop_h = in_h;
    }
    if (crop_w == 0) {
        crop_w = 4;
    }
    if (crop_h == 0) {
        crop_h = 1;
    }

    if (crop_w < in_w || crop_h < in_h) {
        *vip_en |= TOP_VIP_EN_MASK_CROP;
        crop[2] = crop_w;
        crop[3] = crop_h;
        crop[0] = (in_w - crop_w) / 2 / 4 * 4;
        crop[1] = (in_h - crop_h) / 2;
    }

    if (out_w < crop[2] || out_h < crop[3]) {
        *vip_en |= TOP_VIP_EN_MASK_DSCALE;
        *ds_w = out_w;
        *ds_h = out_h;
    }
}

static int isp_start_stream(struct isp_state *isp)
{
    u8  in_bayer  = isp->bayer;
    u32 in_code   = isp->pad_format[ISP_PAD_SINK].code;
    u16 in_width  = isp->pad_format[ISP_PAD_SINK].width;
    u16 in_height = isp->pad_format[ISP_PAD_SINK].height;
    u32 out_code   = isp->pad_format[ISP_PAD_SOURCE].code;
    u16 out_width  = isp->pad_format[ISP_PAD_SOURCE].width;
    u16 out_height = isp->pad_format[ISP_PAD_SOURCE].height;
    u32 out_code_1   = isp->pad_format[ISP_PAD_SOURCE_1].code;
    u16 out_width_1  = isp->pad_format[ISP_PAD_SOURCE_1].width;
    u16 out_height_1 = isp->pad_format[ISP_PAD_SOURCE_1].height;
    u32 vip_en = 0;
    u32 vip_en_1 = 0;
    u16 out_crop[4] = {0, 0, 0, 0};
    u16 out_crop_1[4] = {0, 0, 0, 0};
    u16 dscale_width = out_width, dscale_height = out_height;
    u16 dscale_width_1 = out_width_1, dscale_height_1 = out_height_1;
    u16 osd_rect[4] = {0, 0, 288, 32};
    u32 osd_color_fg = 0x8080ff;
    u32 osd_color_bg = 0x808000;
    u8  osd_blend = 40;

    dev_info(isp->dev, "in %08x(bayer %u) %u x %u, out %08x %u x %u, out_1 %08x %u x %u",
            in_code, in_bayer, in_width, in_height,
            out_code, out_width, out_height,
            out_code_1, out_width_1, out_height_1);

    vip_en |= TOP_VIP_EN_MASK_OSD;
    vip_en_1 |= TOP_VIP_EN_MASK_OSD;

    if (out_code == MEDIA_BUS_FMT_RBG888_1X24) {
        vip_en |= TOP_VIP_EN_MASK_YUV2RGB;
    } else {
        vip_en |= TOP_VIP_EN_MASK_YUV444TO422;
    }
    isp_plan_vip_geom(in_width, in_height, out_width, out_height,
              &vip_en, out_crop, &dscale_width, &dscale_height);

    if (out_code_1 == MEDIA_BUS_FMT_RBG888_1X24) {
        vip_en_1 |= TOP_VIP_EN_MASK_YUV2RGB;
    } else {
        vip_en_1 |= TOP_VIP_EN_MASK_YUV444TO422;
    }
    isp_plan_vip_geom(in_width, in_height, out_width_1, out_height_1,
              &vip_en_1, out_crop_1, &dscale_width_1, &dscale_height_1);

    isp_set_bayer(isp, in_bayer);
    isp_set_width(isp, in_width);
    isp_set_height(isp, in_height);

    isp_set_vip_enable(isp, vip_en);
    isp_set_crop_rect(isp, out_crop);
    isp_set_dscale_resolution(isp, dscale_width, dscale_height);
    isp_set_osd(isp, osd_bitmap, sizeof(osd_bitmap), osd_rect, osd_color_fg, osd_color_bg, osd_blend);
    isp_set_vip_enable_1(isp, vip_en_1);
    isp_set_crop_rect_1(isp, out_crop_1);
    isp_set_dscale_resolution_1(isp, dscale_width_1, dscale_height_1);
    isp_set_osd_1(isp, osd_bitmap, sizeof(osd_bitmap), osd_rect, osd_color_fg, osd_color_bg, osd_blend);

    isp_enable_interrupt(isp, 1<<0); //enable ap_done interrupt
    isp_enable_global_interrupt(isp);
    
    if (isp_is_auto_restart(isp)) {
        isp_start(isp);
    }
    isp->frame_sequence = 0;
    isp->streaming = true;

    return 0;
}

static void isp_stop_stream(struct isp_state *isp)
{
    isp_disable_global_interrupt(isp);
    isp_disable_interrupt(isp, 1<<0);

    //save current cfg
    isp_get_dpc(isp, &cfg_dpc);
    isp_get_dpc_s(isp, &cfg_dpc_s);
    isp_get_blc(isp, &cfg_blc);
    isp_get_blc_s(isp, &cfg_blc_s);
    isp_get_hdr(isp, &cfg_hdr);
    isp_get_bnr(isp, &cfg_bnr);
    isp_get_dgain(isp, &cfg_dgain);
    isp_get_lsc(isp, &cfg_lsc);
    isp_get_demosaic(isp, &cfg_demosaic);
    isp_get_wb(isp, &cfg_wb);
    isp_get_ccm(isp, &cfg_ccm);
    isp_get_drc(isp, &cfg_drc);
    isp_get_gamma(isp, &cfg_gamma);
    isp_get_csc(isp, &cfg_csc);
    isp_get_yuvnr(isp, &cfg_yuvnr);
    isp_get_tdn(isp, &cfg_tdn);
    isp_get_ee(isp, &cfg_ee);
    isp_get_stat_ae_cfg(isp, &cfg_stat_ae);
    isp_get_stat_awb_cfg(isp, &cfg_stat_awb);
    isp_get_stat_af_cfg(isp, &cfg_stat_af);

    // reset
    if (isp->rst_gpio) {
        gpiod_set_value_cansleep(isp->rst_gpio, 1);
        gpiod_set_value_cansleep(isp->rst_gpio, 0);
        udelay(1);
    }
    isp->streaming = false;

    //restore current cfg
    isp_enable_auto_restart(isp, 1);
    isp_set_dpc(isp, &cfg_dpc);
    isp_set_dpc_s(isp, &cfg_dpc_s);
    isp_set_blc(isp, &cfg_blc);
    isp_set_blc_s(isp, &cfg_blc_s);
    isp_set_hdr(isp, &cfg_hdr);
    isp_set_bnr(isp, &cfg_bnr);
    isp_set_dgain(isp, &cfg_dgain);
    isp_set_lsc(isp, &cfg_lsc);
    isp_set_demosaic(isp, &cfg_demosaic);
    isp_set_wb(isp, &cfg_wb);
    isp_set_ccm(isp, &cfg_ccm);
    isp_set_drc(isp, &cfg_drc);
    isp_set_gamma(isp, &cfg_gamma);
    isp_set_csc(isp, &cfg_csc);
    isp_set_yuvnr(isp, &cfg_yuvnr);
    isp_set_tdn(isp, &cfg_tdn);
    isp_set_ee(isp, &cfg_ee);
    isp_set_stat_ae_cfg(isp, &cfg_stat_ae);
    isp_set_stat_awb_cfg(isp, &cfg_stat_awb);
    isp_set_stat_af_cfg(isp, &cfg_stat_af);
}

// static void isp_queue_event_frame_sync(struct isp_state *isp, u32 frame_seq)
// {
//     struct v4l2_event event = {
//         .type = V4L2_EVENT_FRAME_SYNC,
//     };
//     event.u.frame_sync.frame_sequence = frame_seq;
// 
//     v4l2_event_queue(isp->subdev.devnode, &event);
// }

static irqreturn_t isp_irq_handler(int irq, void *data)
{
    struct isp_state *isp = (struct isp_state *)data;
    struct device *dev = isp->dev;
    u32 status;

    status = isp_get_interrupt_status(isp); //clear on read
    dev_info(dev, "IRQ status %08X", status);

    if (status & (1 << 0)) {
        // ap_done
        // isp_queue_event_frame_sync(isp, isp->frame_sequence);
        isp_stat_send_measurement(&isp->stat_node);
        isp->frame_sequence ++;
    }

    return IRQ_HANDLED;
}

static int isp_s_stream(struct v4l2_subdev *sd, int enable)
{
    struct isp_state *isp = to_ispstate(sd);
    int ret = 0;

    mutex_lock(&isp->lock);

    if (enable == isp->streaming) {
        goto stream_done;
    }

    if (enable) {
        ret = isp_start_stream(isp);
    } else {
        isp_stop_stream(isp);
    }

stream_done:
    mutex_unlock(&isp->lock);
    return ret;
}

static const u32 snk_pad_fmts[] = {
    MEDIA_BUS_FMT_SRGGB12_1X12, MEDIA_BUS_FMT_SGRBG12_1X12, MEDIA_BUS_FMT_SGBRG12_1X12, MEDIA_BUS_FMT_SBGGR12_1X12,
    MEDIA_BUS_FMT_SRGGB10_1X10, MEDIA_BUS_FMT_SGRBG10_1X10, MEDIA_BUS_FMT_SGBRG10_1X10, MEDIA_BUS_FMT_SBGGR10_1X10,
    MEDIA_BUS_FMT_SRGGB8_1X8,   MEDIA_BUS_FMT_SGRBG8_1X8,   MEDIA_BUS_FMT_SGBRG8_1X8, MEDIA_BUS_FMT_SBGGR8_1X8,
    // MEDIA_BUS_FMT_Y12_1X12,     MEDIA_BUS_FMT_Y10_1X10,     MEDIA_BUS_FMT_Y8_1X8,
};
static const u32 src_pad_fmts[]   = {MEDIA_BUS_FMT_UYVY8_1X16, MEDIA_BUS_FMT_VYYUYY8_1X24, MEDIA_BUS_FMT_RBG888_1X24};
static const u32 src_pad_fmts_1[] = {MEDIA_BUS_FMT_UYVY8_1X16, MEDIA_BUS_FMT_VYYUYY8_1X24, MEDIA_BUS_FMT_RBG888_1X24};
static const u32 tdn_pad_fmts[]   = {MEDIA_BUS_FMT_VUY8_1X24};
#define ISP_MAX_WIDTH  4096
#define ISP_MAX_HEIGHT 4096

static struct v4l2_mbus_framefmt *__isp_get_pad_format(struct isp_state *isp, struct v4l2_subdev_state *sd_state, unsigned int pad, u32 which)
{
    struct v4l2_mbus_framefmt *get_fmt;

    switch (which) {
    case V4L2_SUBDEV_FORMAT_TRY:
        get_fmt = v4l2_subdev_get_try_format(&isp->subdev,
                             sd_state, pad);
        break;
    case V4L2_SUBDEV_FORMAT_ACTIVE:
        get_fmt = &isp->pad_format[pad];
        break;
    default:
        get_fmt = NULL;
        break;
    }

    return get_fmt;
}

static int isp_init_cfg(struct v4l2_subdev *sd, struct v4l2_subdev_state *sd_state)
{
    struct isp_state *isp = to_ispstate(sd);
    struct v4l2_mbus_framefmt *format;
    unsigned int i;

    mutex_lock(&isp->lock);
    for (i = 0; i < ISP_MEDIA_PADS; i++) {
        format = v4l2_subdev_get_try_format(sd, sd_state, i);
        *format = isp->pad_format[i];
    }
    mutex_unlock(&isp->lock);

    return 0;
}

static int isp_get_format(struct v4l2_subdev *sd, struct v4l2_subdev_state *sd_state, struct v4l2_subdev_format *fmt)
{
    struct isp_state *isp = to_ispstate(sd);
    struct v4l2_mbus_framefmt *get_fmt;
    int ret = 0;

    mutex_lock(&isp->lock);

    get_fmt = __isp_get_pad_format(isp, sd_state, fmt->pad,
                         fmt->which);
    if (!get_fmt) {
        ret = -EINVAL;
        goto unlock_get_format;
    }

    fmt->format = *get_fmt;

unlock_get_format:
    mutex_unlock(&isp->lock);

    return ret;
}

static int isp_set_format(struct v4l2_subdev *sd, struct v4l2_subdev_state *sd_state, struct v4l2_subdev_format *fmt)
{
    struct isp_state *isp = to_ispstate(sd);
    struct v4l2_mbus_framefmt *set_fmt;
    int ret = 0;

    mutex_lock(&isp->lock);

    set_fmt = __isp_get_pad_format(isp, sd_state,
                          fmt->pad, fmt->which);
    if (!set_fmt) {
        ret = -EINVAL;
        goto unlock_set_format;
    }

    if (fmt->pad == ISP_PAD_SINK || fmt->pad == ISP_PAD_SINK_S) {
        u32 max_width  = ISP_MAX_WIDTH;
        u32 max_height = ISP_MAX_HEIGHT;
        u32 i;
        for (i = 0; i < ARRAY_SIZE(snk_pad_fmts); i++) {
            if (fmt->format.code == snk_pad_fmts[i]) {
                set_fmt->code = fmt->format.code;
                break;
            }
        }
        set_fmt->width  = fmt->format.width > max_width ? max_width : (fmt->format.width / 4 * 4);
        set_fmt->height = fmt->format.height > max_height ? max_height : fmt->format.height;
        set_fmt->colorspace = fmt->format.colorspace;
        if (fmt->pad == ISP_PAD_SINK) {
            switch (fmt->format.code) {
            case MEDIA_BUS_FMT_SRGGB8_1X8:
            case MEDIA_BUS_FMT_SRGGB10_1X10:
            case MEDIA_BUS_FMT_SRGGB12_1X12:
                isp->bayer = 0;
                break;
            case MEDIA_BUS_FMT_SGRBG8_1X8:
            case MEDIA_BUS_FMT_SGRBG10_1X10:
            case MEDIA_BUS_FMT_SGRBG12_1X12:
                isp->bayer = 1;
                break;
            case MEDIA_BUS_FMT_SGBRG8_1X8:
            case MEDIA_BUS_FMT_SGBRG10_1X10:
            case MEDIA_BUS_FMT_SGBRG12_1X12:
                isp->bayer = 2;
                break;
            case MEDIA_BUS_FMT_SBGGR8_1X8:
            case MEDIA_BUS_FMT_SBGGR10_1X10:
            case MEDIA_BUS_FMT_SBGGR12_1X12:
                isp->bayer = 3;
                break;
            default:
                break;
            }
        }
    }
    else if (fmt->pad == ISP_PAD_SOURCE) {
        u32 max_width  = isp->pad_format[ISP_PAD_SINK].width;
        u32 max_height = isp->pad_format[ISP_PAD_SINK].height;
        u32 i;
        for (i = 0; i < ARRAY_SIZE(src_pad_fmts); i++) {
            if (fmt->format.code == src_pad_fmts[i]) {
                set_fmt->code = fmt->format.code;
                break;
            }
        }
        set_fmt->width  = fmt->format.width > max_width ? max_width : (fmt->format.width / 4 * 4);
        set_fmt->height = fmt->format.height > max_height ? max_height : fmt->format.height;
        set_fmt->colorspace = fmt->format.colorspace; //XXX
        set_fmt->ycbcr_enc = fmt->format.ycbcr_enc; //XXX
    }
    else if (fmt->pad == ISP_PAD_SOURCE_1) {
        u32 max_width  = isp->pad_format[ISP_PAD_SINK].width;
        u32 max_height = isp->pad_format[ISP_PAD_SINK].height;
        u32 i;
        for (i = 0; i < ARRAY_SIZE(src_pad_fmts_1); i++) {
            if (fmt->format.code == src_pad_fmts_1[i]) {
                set_fmt->code = fmt->format.code;
                break;
            }
        }
        set_fmt->width  = fmt->format.width > max_width ? max_width : (fmt->format.width / 4 * 4);
        set_fmt->height = fmt->format.height > max_height ? max_height : fmt->format.height;
        set_fmt->colorspace = fmt->format.colorspace; //XXX
        set_fmt->ycbcr_enc = fmt->format.ycbcr_enc; //XXX
    }
    else if (fmt->pad == ISP_PAD_TDN_SINK || fmt->pad == ISP_PAD_TDN_SOURCE) {
        u32 max_width  = isp->pad_format[ISP_PAD_SINK].width;
        u32 max_height = isp->pad_format[ISP_PAD_SINK].height;
        u32 i;
        for (i = 0; i < ARRAY_SIZE(tdn_pad_fmts); i++) {
            if (fmt->format.code == tdn_pad_fmts[i]) {
                set_fmt->code = fmt->format.code;
                break;
            }
        }
        set_fmt->width  = fmt->format.width > max_width ? max_width : (fmt->format.width / 4 * 4);
        set_fmt->height = fmt->format.height > max_height ? max_height : fmt->format.height;
        set_fmt->colorspace = fmt->format.colorspace;
        set_fmt->ycbcr_enc = fmt->format.ycbcr_enc;
    }

    fmt->format = *set_fmt;

unlock_set_format:
    mutex_unlock(&isp->lock);

    return ret;
}

static int isp_enum_mbus_code(struct v4l2_subdev *sd, struct v4l2_subdev_state *sd_state, struct v4l2_subdev_mbus_code_enum *code)
{
    // struct isp_state *isp = to_ispstate(sd);

    if ((code->pad == ISP_PAD_SINK || code->pad == ISP_PAD_SINK_S) &&
        code->index < ARRAY_SIZE(snk_pad_fmts)) {
        code->code = snk_pad_fmts[code->index];
    } else if (code->pad == ISP_PAD_SOURCE && code->index < ARRAY_SIZE(src_pad_fmts)) {
        code->code = src_pad_fmts[code->index];
    } else if (code->pad == ISP_PAD_SOURCE_1 && code->index < ARRAY_SIZE(src_pad_fmts_1)) {
        code->code = src_pad_fmts_1[code->index];
    } else if ((code->pad == ISP_PAD_TDN_SINK || code->pad == ISP_PAD_TDN_SOURCE) &&
           code->index < ARRAY_SIZE(tdn_pad_fmts)) {
        code->code = tdn_pad_fmts[code->index];
    } else {
        return -EINVAL;
    }

    return 0;
}

static int isp_enum_frame_size(struct v4l2_subdev *sd,
                   struct v4l2_subdev_state *state,
                   struct v4l2_subdev_frame_size_enum *fse)
{
    struct isp_state *isp = to_ispstate(sd);

    if (fse->index > 0 || fse->pad >= ISP_MEDIA_PADS) {
        return -EINVAL;
    }

    if (fse->pad == ISP_PAD_SINK || fse->pad == ISP_PAD_SINK_S) {
        fse->min_width  = 64;
        fse->min_height = 64;
        fse->max_width  = 4096;
        fse->max_height = 4096;
    } else if (fse->pad == ISP_PAD_SOURCE || fse->pad == ISP_PAD_SOURCE_1 ||
           fse->pad == ISP_PAD_TDN_SINK || fse->pad == ISP_PAD_TDN_SOURCE) {
        fse->min_width  = 64;
        fse->min_height = 64;
        fse->max_width  = isp->pad_format[ISP_PAD_SINK].width;
        fse->max_height = isp->pad_format[ISP_PAD_SINK].height;
    } else {
        return -EINVAL;
    }
    return 0;
}

/* -----------------------------------------------------------------------------
 * Media Operations
 */

static const struct media_entity_operations isp_media_ops = {
    .link_validate = v4l2_subdev_link_validate
};

static const struct v4l2_subdev_core_ops isp_core_ops = {
    .log_status = isp_log_status,
    .subscribe_event = isp_subscribe_event,
    .unsubscribe_event = v4l2_event_subdev_unsubscribe,
};

static const struct v4l2_subdev_video_ops isp_video_ops = {
    .s_stream = isp_s_stream,
};

static const struct v4l2_subdev_pad_ops isp_pad_ops = {
    .init_cfg = isp_init_cfg,
    .enum_mbus_code = isp_enum_mbus_code,
    .enum_frame_size = isp_enum_frame_size,
    .get_fmt = isp_get_format,
    .set_fmt = isp_set_format,
    .link_validate = v4l2_subdev_link_validate_default,
};

static const struct v4l2_subdev_ops isp_ops = {
    .core = &isp_core_ops,
    .video = &isp_video_ops,
    .pad = &isp_pad_ops
};

static int isp_internal_registered (struct v4l2_subdev *sd)
{
    struct isp_state *isp = to_ispstate(sd);
    return isp_stat_node_register(isp, sd->v4l2_dev);
}

static void isp_internal_unregistered (struct v4l2_subdev *sd)
{
    struct isp_state *isp = to_ispstate(sd);
    isp_stat_node_unregister(isp);
}

static const struct v4l2_subdev_internal_ops isp_internal_ops = {
    .registered    = isp_internal_registered,
    .unregistered  = isp_internal_unregistered,
};

static int isp_probe(struct platform_device *pdev)
{
    struct v4l2_subdev *subdev;
    struct isp_state *isp;
    struct device *dev = &pdev->dev;
    int irq, ret;

    isp = devm_kzalloc(dev, sizeof(*isp), GFP_KERNEL);
    if (!isp) {
        dev_err(dev, "No memory for isp");
        return -ENOMEM;
    }

    isp->dev = dev;

    isp->ap_clk = devm_clk_get(dev, "ap_clk");
    if (IS_ERR(isp->ap_clk)) {
        dev_err(dev, "could not get ap_clk");
        return PTR_ERR(isp->ap_clk);
    }

    isp->rst_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
    if (IS_ERR(isp->rst_gpio)) {
        dev_err(dev, "Failed to get 'reset' gpio");
        return -EINVAL;
    }

    isp->iomem = devm_platform_ioremap_resource(pdev, 0);
    if (IS_ERR(isp->iomem)) {
        dev_err(dev, "No iomem resource in DT");
        return PTR_ERR(isp->iomem);
    }

    irq = platform_get_irq(pdev, 0);
    if (irq < 0) {
        dev_err(dev, "No irq resource in DT");
        return irq;
    }

    ret = devm_request_threaded_irq(dev, irq, NULL,
                    isp_irq_handler, IRQF_ONESHOT,
                    dev_name(dev), isp);
    if (ret) {
        dev_err(dev, "Err = %d Interrupt handler reg failed!\n", ret);
        return ret;
    }

    mutex_init(&isp->lock);

    /* Initialize V4L2 subdevice and media entity */
    isp->pads[ISP_PAD_SINK].flags = MEDIA_PAD_FL_SINK;
    isp->pads[ISP_PAD_SINK_S].flags = MEDIA_PAD_FL_SINK;
    isp->pads[ISP_PAD_SOURCE].flags = MEDIA_PAD_FL_SOURCE;
    isp->pads[ISP_PAD_SOURCE_1].flags = MEDIA_PAD_FL_SOURCE;
    isp->pads[ISP_PAD_TDN_SINK].flags = MEDIA_PAD_FL_SINK;
    isp->pads[ISP_PAD_TDN_SOURCE].flags = MEDIA_PAD_FL_SOURCE;
    isp->pad_format[ISP_PAD_SINK].code = snk_pad_fmts[0];
    isp->pad_format[ISP_PAD_SINK].field = V4L2_FIELD_NONE;
    isp->pad_format[ISP_PAD_SINK].colorspace = V4L2_COLORSPACE_RAW;
    isp->pad_format[ISP_PAD_SINK].width = 3840;
    isp->pad_format[ISP_PAD_SINK].height = 2160;
    isp->pad_format[ISP_PAD_SINK_S] = isp->pad_format[ISP_PAD_SINK];
    isp->pad_format[ISP_PAD_SOURCE] = isp->pad_format[ISP_PAD_SINK];
    isp->pad_format[ISP_PAD_SOURCE].code = src_pad_fmts[0];
    isp->pad_format[ISP_PAD_SOURCE].colorspace = V4L2_COLORSPACE_SMPTE170M; //XXX
    isp->pad_format[ISP_PAD_SOURCE].ycbcr_enc = V4L2_YCBCR_ENC_601; //XXX
    isp->pad_format[ISP_PAD_SOURCE_1] = isp->pad_format[ISP_PAD_SOURCE];
    isp->pad_format[ISP_PAD_TDN_SINK] = isp->pad_format[ISP_PAD_SINK];
    isp->pad_format[ISP_PAD_TDN_SINK].code = tdn_pad_fmts[0];
    isp->pad_format[ISP_PAD_TDN_SINK].colorspace = V4L2_COLORSPACE_SMPTE170M;
    isp->pad_format[ISP_PAD_TDN_SINK].ycbcr_enc = V4L2_YCBCR_ENC_601;
    isp->pad_format[ISP_PAD_TDN_SOURCE] = isp->pad_format[ISP_PAD_TDN_SINK];

    /* power on */
    ret = isp_power_on(isp);
    if (ret < 0) {
        goto error;
    }

    /* Initialize the isp hardware */
    ret = isp_hw_init_default(isp);
    if (ret < 0) {
        goto error;
    }

    /* Initialize ctrl handler */
    ret = isp_config_init_ctrl_handler(isp);
    if (ret < 0) {
        goto error;
    }

    /* Initialize V4L2 subdevice and media entity */
    subdev = &isp->subdev;
    v4l2_subdev_init(subdev, &isp_ops);
    subdev->dev = dev;
    subdev->internal_ops = &isp_internal_ops;
    strscpy(subdev->name, dev_name(dev), sizeof(subdev->name));
    subdev->flags |= V4L2_SUBDEV_FL_HAS_EVENTS | V4L2_SUBDEV_FL_HAS_DEVNODE;
    subdev->entity.ops = &isp_media_ops;
    v4l2_set_subdevdata(subdev, isp);

    ret = media_entity_pads_init(&subdev->entity, ISP_MEDIA_PADS,
                     isp->pads);
    if (ret < 0) {
        dev_err(dev, "init media entity pads fail");
        goto error;
    }

    platform_set_drvdata(pdev, isp);

    ret = v4l2_async_register_subdev(subdev);
    if (ret < 0) {
        dev_err(dev, "failed to register subdev\n");
        goto error;
    }

    dev_info(dev, ISP_DRIVER_NAME " driver probed!");

    return 0;
error:
    media_entity_cleanup(&subdev->entity);
    isp_power_off(isp);
    mutex_destroy(&isp->lock);
    return ret;
}

static int isp_remove(struct platform_device *pdev)
{
    struct isp_state *isp = platform_get_drvdata(pdev);
    struct v4l2_subdev *subdev = &isp->subdev;

    v4l2_async_unregister_subdev(subdev);
    media_entity_cleanup(&subdev->entity);
    isp_power_off(isp);
    mutex_destroy(&isp->lock);

    return 0;
}

static const struct of_device_id isp_of_id_table[] = {
    { .compatible = "xlnx,cisp-lite-1.0", },
    { }
};
MODULE_DEVICE_TABLE(of, isp_of_id_table);

static struct platform_driver isp_driver = {
    .driver = {
        .name        = ISP_DRIVER_NAME,
        .of_match_table    = isp_of_id_table,
    },
    .probe            = isp_probe,
    .remove            = isp_remove,
};

module_platform_driver(isp_driver);

MODULE_AUTHOR("xinquan bian <544177215@qq.com>");
MODULE_DESCRIPTION("CISP Lite Driver");
MODULE_LICENSE("GPL v2");
