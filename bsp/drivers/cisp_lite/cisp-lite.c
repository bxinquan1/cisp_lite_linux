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

////////////////////////////////////////////////////////////////////////////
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
// 0x0010 : Data signal of bayer
//          bit 1~0 - bayer[1:0] (Read/Write)
//          others  - reserved
// 0x0014 : reserved
// 0x0018 : Data signal of width
//          bit 13~0 - width[13:0] (Read/Write)
//          others   - reserved
// 0x001c : reserved
// 0x0020 : Data signal of height
//          bit 13~0 - height[13:0] (Read/Write)
//          others   - reserved
// 0x0024 : reserved
// 0x0028 : Data signal of enable
//          bit 31~0 - enable[31:0] (Read/Write)
// 0x002c : reserved
// 0x0030 : Data signal of dpc_threshold
//          bit 11~0 - dpc_threshold[11:0] (Read/Write)
//          others   - reserved
// 0x0034 : reserved
// 0x0090 : Data signal of dgain_gain
//          bit 11~0 - dgain_gain[11:0] (Read/Write)
//          others   - reserved
// 0x0094 : reserved
// 0x0098 : Data signal of lsc_grid_width
//          bit 13~0 - lsc_grid_width[13:0] (Read/Write)
//          others   - reserved
// 0x009c : reserved
// 0x00a0 : Data signal of lsc_grid_height
//          bit 13~0 - lsc_grid_height[13:0] (Read/Write)
//          others   - reserved
// 0x00a4 : reserved
// 0x00a8 : Data signal of lsc_grid_width_mul
//          bit 15~0 - lsc_grid_width_mul[15:0] (Read/Write)
//          others   - reserved
// 0x00ac : reserved
// 0x00b0 : Data signal of lsc_grid_width_rshift
//          bit 3~0 - lsc_grid_width_rshift[3:0] (Read/Write)
//          others  - reserved
// 0x00b4 : reserved
// 0x00b8 : Data signal of lsc_grid_height_mul
//          bit 15~0 - lsc_grid_height_mul[15:0] (Read/Write)
//          others   - reserved
// 0x00bc : reserved
// 0x00c0 : Data signal of lsc_grid_height_rshift
//          bit 3~0 - lsc_grid_height_rshift[3:0] (Read/Write)
//          others  - reserved
// 0x00c4 : reserved
// 0x0138 : Data signal of ynr_cnr_level
//          bit 3~0 - ynr_cnr_level[3:0] (Read/Write)
//          others  - reserved
// 0x013c : reserved
// 0x0200 : Data signal of ee_strength
//          bit 7~0 - ee_strength[7:0] (Read/Write)
//          others  - reserved
// 0x0204 : reserved
// 0x0208 : Data signal of vip_enable
//          bit 31~0 - vip_enable[31:0] (Read/Write)
// 0x020c : reserved
// 0x0218 : Data signal of dscale_h
//          bit 1~0 - dscale_h[1:0] (Read/Write)
//          others  - reserved
// 0x021c : reserved
// 0x0220 : Data signal of dscale_v
//          bit 1~0 - dscale_v[1:0] (Read/Write)
//          others  - reserved
// 0x0224 : reserved
// 0x0230 : Data signal of osd_color_fg
//          bit 23~0 - osd_color_fg[23:0] (Read/Write)
//          others   - reserved
// 0x0234 : reserved
// 0x0238 : Data signal of osd_color_bg
//          bit 23~0 - osd_color_bg[23:0] (Read/Write)
//          others   - reserved
// 0x023c : reserved
// 0x0240 : Data signal of osd_blend
//          bit 7~0 - osd_blend[7:0] (Read/Write)
//          others  - reserved
// 0x0244 : reserved
// 0x0248 : Data signal of yuv444to422_mode
//          bit 1~0 - yuv444to422_mode[1:0] (Read/Write)
//          others  - reserved
// 0x024c : reserved
// 0x0250 : Data signal of vip_enable_1
//          bit 31~0 - vip_enable_1[31:0] (Read/Write)
// 0x0254 : reserved
// 0x0260 : Data signal of dscale_h_1
//          bit 1~0 - dscale_h_1[1:0] (Read/Write)
//          others  - reserved
// 0x0264 : reserved
// 0x0268 : Data signal of dscale_v_1
//          bit 1~0 - dscale_v_1[1:0] (Read/Write)
//          others  - reserved
// 0x026c : reserved
// 0x0278 : Data signal of osd_color_fg_1
//          bit 23~0 - osd_color_fg_1[23:0] (Read/Write)
//          others   - reserved
// 0x027c : reserved
// 0x0280 : Data signal of osd_color_bg_1
//          bit 23~0 - osd_color_bg_1[23:0] (Read/Write)
//          others   - reserved
// 0x0284 : reserved
// 0x0288 : Data signal of osd_blend_1
//          bit 7~0 - osd_blend_1[7:0] (Read/Write)
//          others  - reserved
// 0x028c : reserved
// 0x0290 : Data signal of yuv444to422_mode_1
//          bit 1~0 - yuv444to422_mode_1[1:0] (Read/Write)
//          others  - reserved
// 0x0294 : reserved
// 0x0038 ~
// 0x003f : Memory 'blc_black_val' (4 * 12b)
//          Word n : bit [11: 0] - blc_black_val[2n]
//                   bit [27:16] - blc_black_val[2n+1]
//                   others      - reserved
// 0x0040 ~
// 0x0047 : Memory 'blc_mul_coeff' (4 * 12b)
//          Word n : bit [11: 0] - blc_mul_coeff[2n]
//                   bit [27:16] - blc_mul_coeff[2n+1]
//                   others      - reserved
// 0x0048 ~
// 0x004f : Memory 'bnr_space_kernel_2' (4 * 5b)
//          Word n : bit [ 4: 0] - bnr_space_kernel_2[4n]
//                   bit [12: 8] - bnr_space_kernel_2[4n+1]
//                   bit [20:16] - bnr_space_kernel_2[4n+2]
//                   bit [28:24] - bnr_space_kernel_2[4n+3]
//                   others      - reserved
// 0x0050 ~
// 0x005f : Memory 'bnr_space_kernel_1' (9 * 5b)
//          Word n : bit [ 4: 0] - bnr_space_kernel_1[4n]
//                   bit [12: 8] - bnr_space_kernel_1[4n+1]
//                   bit [20:16] - bnr_space_kernel_1[4n+2]
//                   bit [28:24] - bnr_space_kernel_1[4n+3]
//                   others      - reserved
// 0x0060 ~
// 0x007f : Memory 'bnr_color_curve_x' (9 * 12b)
//          Word n : bit [11: 0] - bnr_color_curve_x[2n]
//                   bit [27:16] - bnr_color_curve_x[2n+1]
//                   others      - reserved
// 0x0080 ~
// 0x008f : Memory 'bnr_color_curve_y' (9 * 5b)
//          Word n : bit [ 4: 0] - bnr_color_curve_y[4n]
//                   bit [12: 8] - bnr_color_curve_y[4n+1]
//                   bit [20:16] - bnr_color_curve_y[4n+2]
//                   bit [28:24] - bnr_color_curve_y[4n+3]
//                   others      - reserved
// 0x00c8 ~
// 0x00cf : Memory 'stat_ae_rect' (4 * 14b)
//          Word n : bit [13: 0] - stat_ae_rect[2n]
//                   bit [29:16] - stat_ae_rect[2n+1]
//                   others      - reserved
// 0x00d0 ~
// 0x00d7 : Memory 'stat_awb_rect' (4 * 14b)
//          Word n : bit [13: 0] - stat_awb_rect[2n]
//                   bit [29:16] - stat_awb_rect[2n+1]
//                   others      - reserved
// 0x00d8 ~
// 0x00df : Memory 'stat_awb_min_val' (3 * 12b)
//          Word n : bit [11: 0] - stat_awb_min_val[2n]
//                   bit [27:16] - stat_awb_min_val[2n+1]
//                   others      - reserved
// 0x00e0 ~
// 0x00ff : Memory 'stat_ae_out_cnt' (4 * 36b)
//          Word 2n   : bit [31:0] - stat_ae_out_cnt[n][31: 0]
//          Word 2n+1 : bit [ 3:0] - stat_ae_out_cnt[n][35:32]
//                      others     - reserved
// 0x0100 ~
// 0x011f : Memory 'stat_ae_out_sum' (4 * 36b)
//          Word 2n   : bit [31:0] - stat_ae_out_sum[n][31: 0]
//          Word 2n+1 : bit [ 3:0] - stat_ae_out_sum[n][35:32]
//                      others     - reserved
// 0x0120 ~
// 0x0127 : Memory 'stat_awb_max_val' (3 * 12b)
//          Word n : bit [11: 0] - stat_awb_max_val[2n]
//                   bit [27:16] - stat_awb_max_val[2n+1]
//                   others      - reserved
// 0x0128 ~
// 0x012f : Memory 'wb_gain' (3 * 12b)
//          Word n : bit [11: 0] - wb_gain[2n]
//                   bit [27:16] - wb_gain[2n+1]
//                   others      - reserved
// 0x0130 ~
// 0x0137 : Memory 'ccm_offset' (3 * 12b)
//          Word n : bit [11: 0] - ccm_offset[2n]
//                   bit [27:16] - ccm_offset[2n+1]
//                   others      - reserved
// 0x0140 ~
// 0x015f : Memory 'stat_awb_out_cnt' (3 * 36b)
//          Word 2n   : bit [31:0] - stat_awb_out_cnt[n][31: 0]
//          Word 2n+1 : bit [ 3:0] - stat_awb_out_cnt[n][35:32]
//                      others     - reserved
// 0x0160 ~
// 0x017f : Memory 'stat_awb_out_sum' (3 * 36b)
//          Word 2n   : bit [31:0] - stat_awb_out_sum[n][31: 0]
//          Word 2n+1 : bit [ 3:0] - stat_awb_out_sum[n][35:32]
//                      others     - reserved
// 0x0180 ~
// 0x019f : Memory 'ccm_matrix' (9 * 12b)
//          Word n : bit [11: 0] - ccm_matrix[2n]
//                   bit [27:16] - ccm_matrix[2n+1]
//                   others      - reserved
// 0x01a0 ~
// 0x01af : Memory 'ynr_color_curve_x' (9 * 8b)
//          Word n : bit [ 7: 0] - ynr_color_curve_x[4n]
//                   bit [15: 8] - ynr_color_curve_x[4n+1]
//                   bit [23:16] - ynr_color_curve_x[4n+2]
//                   bit [31:24] - ynr_color_curve_x[4n+3]
// 0x01b0 ~
// 0x01bf : Memory 'ynr_color_curve_y' (9 * 5b)
//          Word n : bit [ 4: 0] - ynr_color_curve_y[4n]
//                   bit [12: 8] - ynr_color_curve_y[4n+1]
//                   bit [20:16] - ynr_color_curve_y[4n+2]
//                   bit [28:24] - ynr_color_curve_y[4n+3]
//                   others      - reserved
// 0x01c0 ~
// 0x01ff : Memory 'ynr_space_kernel' (49 * 5b)
//          Word n : bit [ 4: 0] - ynr_space_kernel[4n]
//                   bit [12: 8] - ynr_space_kernel[4n+1]
//                   bit [20:16] - ynr_space_kernel[4n+2]
//                   bit [28:24] - ynr_space_kernel[4n+3]
//                   others      - reserved
// 0x0210 ~
// 0x0217 : Memory 'crop_rect' (4 * 14b)
//          Word n : bit [13: 0] - crop_rect[2n]
//                   bit [29:16] - crop_rect[2n+1]
//                   others      - reserved
// 0x0228 ~
// 0x022f : Memory 'osd_rect' (4 * 14b)
//          Word n : bit [13: 0] - osd_rect[2n]
//                   bit [29:16] - osd_rect[2n+1]
//                   others      - reserved
// 0x0258 ~
// 0x025f : Memory 'crop_rect_1' (4 * 14b)
//          Word n : bit [13: 0] - crop_rect_1[2n]
//                   bit [29:16] - crop_rect_1[2n+1]
//                   others      - reserved
// 0x0270 ~
// 0x0277 : Memory 'osd_rect_1' (4 * 14b)
//          Word n : bit [13: 0] - osd_rect_1[2n]
//                   bit [29:16] - osd_rect_1[2n+1]
//                   others      - reserved
// 0x0400 ~
// 0x07ff : Memory 'gamma_lut_table' (768 * 8b)
//          Word n : bit [ 7: 0] - gamma_lut_table[4n]
//                   bit [15: 8] - gamma_lut_table[4n+1]
//                   bit [23:16] - gamma_lut_table[4n+2]
//                   bit [31:24] - gamma_lut_table[4n+3]
// 0x0800 ~
// 0x0fff : Memory 'lsc_grid_gain_table' (768 * 12b)
//          Word n : bit [11: 0] - lsc_grid_gain_table[2n]
//                   bit [27:16] - lsc_grid_gain_table[2n+1]
//                   others      - reserved
// 0x1000 ~
// 0x17ff : Memory 'osd_ram' (2048 * 8b)
//          Word n : bit [ 7: 0] - osd_ram[4n]
//                   bit [15: 8] - osd_ram[4n+1]
//                   bit [23:16] - osd_ram[4n+2]
//                   bit [31:24] - osd_ram[4n+3]
// 0x1800 ~
// 0x1fff : Memory 'osd_ram_1' (2048 * 8b)
//          Word n : bit [ 7: 0] - osd_ram_1[4n]
//                   bit [15: 8] - osd_ram_1[4n+1]
//                   bit [23:16] - osd_ram_1[4n+2]
//                   bit [31:24] - osd_ram_1[4n+3]
// 0x2000 ~
// 0x3fff : Memory 'stat_ae_out_hist' (1024 * 36b)
//          Word 2n   : bit [31:0] - stat_ae_out_hist[n][31: 0]
//          Word 2n+1 : bit [ 3:0] - stat_ae_out_hist[n][35:32]
//                      others     - reserved
// (SC = Self Clear, COR = Clear on Read, TOW = Toggle on Write, COH = Clear on Handshake)

#define XCISP_LITE_CTRL_ADDR_AP_CTRL                     0x0000
#define XCISP_LITE_CTRL_ADDR_GIE                         0x0004
#define XCISP_LITE_CTRL_ADDR_IER                         0x0008
#define XCISP_LITE_CTRL_ADDR_ISR                         0x000c
#define XCISP_LITE_CTRL_ADDR_BAYER_DATA                  0x0010
#define XCISP_LITE_CTRL_BITS_BAYER_DATA                  2
#define XCISP_LITE_CTRL_ADDR_WIDTH_DATA                  0x0018
#define XCISP_LITE_CTRL_BITS_WIDTH_DATA                  14
#define XCISP_LITE_CTRL_ADDR_HEIGHT_DATA                 0x0020
#define XCISP_LITE_CTRL_BITS_HEIGHT_DATA                 14
#define XCISP_LITE_CTRL_ADDR_ENABLE_DATA                 0x0028
#define XCISP_LITE_CTRL_BITS_ENABLE_DATA                 32
#define XCISP_LITE_CTRL_ADDR_DPC_THRESHOLD_DATA          0x0030
#define XCISP_LITE_CTRL_BITS_DPC_THRESHOLD_DATA          12
#define XCISP_LITE_CTRL_ADDR_DGAIN_GAIN_DATA             0x0090
#define XCISP_LITE_CTRL_BITS_DGAIN_GAIN_DATA             12
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_DATA         0x0098
#define XCISP_LITE_CTRL_BITS_LSC_GRID_WIDTH_DATA         14
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_DATA        0x00a0
#define XCISP_LITE_CTRL_BITS_LSC_GRID_HEIGHT_DATA        14
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_MUL_DATA     0x00a8
#define XCISP_LITE_CTRL_BITS_LSC_GRID_WIDTH_MUL_DATA     16
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_RSHIFT_DATA  0x00b0
#define XCISP_LITE_CTRL_BITS_LSC_GRID_WIDTH_RSHIFT_DATA  4
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_MUL_DATA    0x00b8
#define XCISP_LITE_CTRL_BITS_LSC_GRID_HEIGHT_MUL_DATA    16
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_RSHIFT_DATA 0x00c0
#define XCISP_LITE_CTRL_BITS_LSC_GRID_HEIGHT_RSHIFT_DATA 4
#define XCISP_LITE_CTRL_ADDR_YNR_CNR_LEVEL_DATA          0x0138
#define XCISP_LITE_CTRL_BITS_YNR_CNR_LEVEL_DATA          4
#define XCISP_LITE_CTRL_ADDR_EE_STRENGTH_DATA            0x0200
#define XCISP_LITE_CTRL_BITS_EE_STRENGTH_DATA            8
#define XCISP_LITE_CTRL_ADDR_VIP_ENABLE_DATA             0x0208
#define XCISP_LITE_CTRL_BITS_VIP_ENABLE_DATA             32
#define XCISP_LITE_CTRL_ADDR_DSCALE_H_DATA               0x0218
#define XCISP_LITE_CTRL_BITS_DSCALE_H_DATA               2
#define XCISP_LITE_CTRL_ADDR_DSCALE_V_DATA               0x0220
#define XCISP_LITE_CTRL_BITS_DSCALE_V_DATA               2
#define XCISP_LITE_CTRL_ADDR_OSD_COLOR_FG_DATA           0x0230
#define XCISP_LITE_CTRL_BITS_OSD_COLOR_FG_DATA           24
#define XCISP_LITE_CTRL_ADDR_OSD_COLOR_BG_DATA           0x0238
#define XCISP_LITE_CTRL_BITS_OSD_COLOR_BG_DATA           24
#define XCISP_LITE_CTRL_ADDR_OSD_BLEND_DATA              0x0240
#define XCISP_LITE_CTRL_BITS_OSD_BLEND_DATA              8
#define XCISP_LITE_CTRL_ADDR_YUV444TO422_MODE_DATA       0x0248
#define XCISP_LITE_CTRL_BITS_YUV444TO422_MODE_DATA       2
#define XCISP_LITE_CTRL_ADDR_VIP_ENABLE_1_DATA           0x0250
#define XCISP_LITE_CTRL_BITS_VIP_ENABLE_1_DATA           32
#define XCISP_LITE_CTRL_ADDR_DSCALE_H_1_DATA             0x0260
#define XCISP_LITE_CTRL_BITS_DSCALE_H_1_DATA             2
#define XCISP_LITE_CTRL_ADDR_DSCALE_V_1_DATA             0x0268
#define XCISP_LITE_CTRL_BITS_DSCALE_V_1_DATA             2
#define XCISP_LITE_CTRL_ADDR_OSD_COLOR_FG_1_DATA         0x0278
#define XCISP_LITE_CTRL_BITS_OSD_COLOR_FG_1_DATA         24
#define XCISP_LITE_CTRL_ADDR_OSD_COLOR_BG_1_DATA         0x0280
#define XCISP_LITE_CTRL_BITS_OSD_COLOR_BG_1_DATA         24
#define XCISP_LITE_CTRL_ADDR_OSD_BLEND_1_DATA            0x0288
#define XCISP_LITE_CTRL_BITS_OSD_BLEND_1_DATA            8
#define XCISP_LITE_CTRL_ADDR_YUV444TO422_MODE_1_DATA     0x0290
#define XCISP_LITE_CTRL_BITS_YUV444TO422_MODE_1_DATA     2
#define XCISP_LITE_CTRL_ADDR_BLC_BLACK_VAL_BASE          0x0038
#define XCISP_LITE_CTRL_ADDR_BLC_BLACK_VAL_HIGH          0x003f
#define XCISP_LITE_CTRL_WIDTH_BLC_BLACK_VAL              12
#define XCISP_LITE_CTRL_DEPTH_BLC_BLACK_VAL              4
#define XCISP_LITE_CTRL_ADDR_BLC_MUL_COEFF_BASE          0x0040
#define XCISP_LITE_CTRL_ADDR_BLC_MUL_COEFF_HIGH          0x0047
#define XCISP_LITE_CTRL_WIDTH_BLC_MUL_COEFF              12
#define XCISP_LITE_CTRL_DEPTH_BLC_MUL_COEFF              4
#define XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_2_BASE     0x0048
#define XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_2_HIGH     0x004f
#define XCISP_LITE_CTRL_WIDTH_BNR_SPACE_KERNEL_2         5
#define XCISP_LITE_CTRL_DEPTH_BNR_SPACE_KERNEL_2         4
#define XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_1_BASE     0x0050
#define XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_1_HIGH     0x005f
#define XCISP_LITE_CTRL_WIDTH_BNR_SPACE_KERNEL_1         5
#define XCISP_LITE_CTRL_DEPTH_BNR_SPACE_KERNEL_1         9
#define XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_X_BASE      0x0060
#define XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_X_HIGH      0x007f
#define XCISP_LITE_CTRL_WIDTH_BNR_COLOR_CURVE_X          12
#define XCISP_LITE_CTRL_DEPTH_BNR_COLOR_CURVE_X          9
#define XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_Y_BASE      0x0080
#define XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_Y_HIGH      0x008f
#define XCISP_LITE_CTRL_WIDTH_BNR_COLOR_CURVE_Y          5
#define XCISP_LITE_CTRL_DEPTH_BNR_COLOR_CURVE_Y          9
#define XCISP_LITE_CTRL_ADDR_STAT_AE_RECT_BASE           0x00c8
#define XCISP_LITE_CTRL_ADDR_STAT_AE_RECT_HIGH           0x00cf
#define XCISP_LITE_CTRL_WIDTH_STAT_AE_RECT               14
#define XCISP_LITE_CTRL_DEPTH_STAT_AE_RECT               4
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_RECT_BASE          0x00d0
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_RECT_HIGH          0x00d7
#define XCISP_LITE_CTRL_WIDTH_STAT_AWB_RECT              14
#define XCISP_LITE_CTRL_DEPTH_STAT_AWB_RECT              4
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_MIN_VAL_BASE       0x00d8
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_MIN_VAL_HIGH       0x00df
#define XCISP_LITE_CTRL_WIDTH_STAT_AWB_MIN_VAL           12
#define XCISP_LITE_CTRL_DEPTH_STAT_AWB_MIN_VAL           3
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_CNT_BASE        0x00e0
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_CNT_HIGH        0x00ff
#define XCISP_LITE_CTRL_WIDTH_STAT_AE_OUT_CNT            36
#define XCISP_LITE_CTRL_DEPTH_STAT_AE_OUT_CNT            4
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_SUM_BASE        0x0100
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_SUM_HIGH        0x011f
#define XCISP_LITE_CTRL_WIDTH_STAT_AE_OUT_SUM            36
#define XCISP_LITE_CTRL_DEPTH_STAT_AE_OUT_SUM            4
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_MAX_VAL_BASE       0x0120
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_MAX_VAL_HIGH       0x0127
#define XCISP_LITE_CTRL_WIDTH_STAT_AWB_MAX_VAL           12
#define XCISP_LITE_CTRL_DEPTH_STAT_AWB_MAX_VAL           3
#define XCISP_LITE_CTRL_ADDR_WB_GAIN_BASE                0x0128
#define XCISP_LITE_CTRL_ADDR_WB_GAIN_HIGH                0x012f
#define XCISP_LITE_CTRL_WIDTH_WB_GAIN                    12
#define XCISP_LITE_CTRL_DEPTH_WB_GAIN                    3
#define XCISP_LITE_CTRL_ADDR_CCM_OFFSET_BASE             0x0130
#define XCISP_LITE_CTRL_ADDR_CCM_OFFSET_HIGH             0x0137
#define XCISP_LITE_CTRL_WIDTH_CCM_OFFSET                 12
#define XCISP_LITE_CTRL_DEPTH_CCM_OFFSET                 3
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_CNT_BASE       0x0140
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_CNT_HIGH       0x015f
#define XCISP_LITE_CTRL_WIDTH_STAT_AWB_OUT_CNT           36
#define XCISP_LITE_CTRL_DEPTH_STAT_AWB_OUT_CNT           3
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_SUM_BASE       0x0160
#define XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_SUM_HIGH       0x017f
#define XCISP_LITE_CTRL_WIDTH_STAT_AWB_OUT_SUM           36
#define XCISP_LITE_CTRL_DEPTH_STAT_AWB_OUT_SUM           3
#define XCISP_LITE_CTRL_ADDR_CCM_MATRIX_BASE             0x0180
#define XCISP_LITE_CTRL_ADDR_CCM_MATRIX_HIGH             0x019f
#define XCISP_LITE_CTRL_WIDTH_CCM_MATRIX                 12
#define XCISP_LITE_CTRL_DEPTH_CCM_MATRIX                 9
#define XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_X_BASE      0x01a0
#define XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_X_HIGH      0x01af
#define XCISP_LITE_CTRL_WIDTH_YNR_COLOR_CURVE_X          8
#define XCISP_LITE_CTRL_DEPTH_YNR_COLOR_CURVE_X          9
#define XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_Y_BASE      0x01b0
#define XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_Y_HIGH      0x01bf
#define XCISP_LITE_CTRL_WIDTH_YNR_COLOR_CURVE_Y          5
#define XCISP_LITE_CTRL_DEPTH_YNR_COLOR_CURVE_Y          9
#define XCISP_LITE_CTRL_ADDR_YNR_SPACE_KERNEL_BASE       0x01c0
#define XCISP_LITE_CTRL_ADDR_YNR_SPACE_KERNEL_HIGH       0x01ff
#define XCISP_LITE_CTRL_WIDTH_YNR_SPACE_KERNEL           5
#define XCISP_LITE_CTRL_DEPTH_YNR_SPACE_KERNEL           49
#define XCISP_LITE_CTRL_ADDR_CROP_RECT_BASE              0x0210
#define XCISP_LITE_CTRL_ADDR_CROP_RECT_HIGH              0x0217
#define XCISP_LITE_CTRL_WIDTH_CROP_RECT                  14
#define XCISP_LITE_CTRL_DEPTH_CROP_RECT                  4
#define XCISP_LITE_CTRL_ADDR_OSD_RECT_BASE               0x0228
#define XCISP_LITE_CTRL_ADDR_OSD_RECT_HIGH               0x022f
#define XCISP_LITE_CTRL_WIDTH_OSD_RECT                   14
#define XCISP_LITE_CTRL_DEPTH_OSD_RECT                   4
#define XCISP_LITE_CTRL_ADDR_CROP_RECT_1_BASE            0x0258
#define XCISP_LITE_CTRL_ADDR_CROP_RECT_1_HIGH            0x025f
#define XCISP_LITE_CTRL_WIDTH_CROP_RECT_1                14
#define XCISP_LITE_CTRL_DEPTH_CROP_RECT_1                4
#define XCISP_LITE_CTRL_ADDR_OSD_RECT_1_BASE             0x0270
#define XCISP_LITE_CTRL_ADDR_OSD_RECT_1_HIGH             0x0277
#define XCISP_LITE_CTRL_WIDTH_OSD_RECT_1                 14
#define XCISP_LITE_CTRL_DEPTH_OSD_RECT_1                 4
#define XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_BASE        0x0400
#define XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_HIGH        0x07ff
#define XCISP_LITE_CTRL_WIDTH_GAMMA_LUT_TABLE            8
#define XCISP_LITE_CTRL_DEPTH_GAMMA_LUT_TABLE            768
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_BASE    0x0800
#define XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_HIGH    0x0fff
#define XCISP_LITE_CTRL_WIDTH_LSC_GRID_GAIN_TABLE        12
#define XCISP_LITE_CTRL_DEPTH_LSC_GRID_GAIN_TABLE        768
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_BASE                0x1000
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_HIGH                0x17ff
#define XCISP_LITE_CTRL_WIDTH_OSD_RAM                    8
#define XCISP_LITE_CTRL_DEPTH_OSD_RAM                    2048
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_1_BASE              0x1800
#define XCISP_LITE_CTRL_ADDR_OSD_RAM_1_HIGH              0x1fff
#define XCISP_LITE_CTRL_WIDTH_OSD_RAM_1                  8
#define XCISP_LITE_CTRL_DEPTH_OSD_RAM_1                  2048
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_HIST_BASE       0x2000
#define XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_HIST_HIGH       0x3fff
#define XCISP_LITE_CTRL_WIDTH_STAT_AE_OUT_HIST           36
#define XCISP_LITE_CTRL_DEPTH_STAT_AE_OUT_HIST           1024


#define TOP_ISP_EN_BIT_DPC         0
#define TOP_ISP_EN_BIT_BLC         1
#define TOP_ISP_EN_BIT_BNR         2
#define TOP_ISP_EN_BIT_DGAIN       3
#define TOP_ISP_EN_BIT_LSC         4
#define TOP_ISP_EN_BIT_DEMOSAIC    5
#define TOP_ISP_EN_BIT_WB          6
#define TOP_ISP_EN_BIT_CCM         7
#define TOP_ISP_EN_BIT_GAMMA       8
#define TOP_ISP_EN_BIT_CSC         9
#define TOP_ISP_EN_BIT_YUVNR       10
#define TOP_ISP_EN_BIT_EE          11
#define TOP_ISP_EN_BIT_STAT_AE     12
#define TOP_ISP_EN_BIT_STAT_AWB    13
#define TOP_VIP_EN_BIT_YUV2RGB     0
#define TOP_VIP_EN_BIT_CROP        1
#define TOP_VIP_EN_BIT_DSCALE      2
#define TOP_VIP_EN_BIT_OSD         3
#define TOP_VIP_EN_BIT_YUV444TO422 4
#define TOP_ISP_EN_MASK_DPC            (1UL << TOP_ISP_EN_BIT_DPC        )
#define TOP_ISP_EN_MASK_BLC            (1UL << TOP_ISP_EN_BIT_BLC        )
#define TOP_ISP_EN_MASK_BNR            (1UL << TOP_ISP_EN_BIT_BNR        )
#define TOP_ISP_EN_MASK_DGAIN          (1UL << TOP_ISP_EN_BIT_DGAIN      )
#define TOP_ISP_EN_MASK_LSC            (1UL << TOP_ISP_EN_BIT_LSC        )
#define TOP_ISP_EN_MASK_DEMOSAIC       (1UL << TOP_ISP_EN_BIT_DEMOSAIC   )
#define TOP_ISP_EN_MASK_WB             (1UL << TOP_ISP_EN_BIT_WB         )
#define TOP_ISP_EN_MASK_CCM            (1UL << TOP_ISP_EN_BIT_CCM        )
#define TOP_ISP_EN_MASK_GAMMA          (1UL << TOP_ISP_EN_BIT_GAMMA      )
#define TOP_ISP_EN_MASK_CSC            (1UL << TOP_ISP_EN_BIT_CSC        )
#define TOP_ISP_EN_MASK_YUVNR          (1UL << TOP_ISP_EN_BIT_YUVNR      )
#define TOP_ISP_EN_MASK_EE             (1UL << TOP_ISP_EN_BIT_EE         )
#define TOP_ISP_EN_MASK_STAT_AE        (1UL << TOP_ISP_EN_BIT_STAT_AE    )
#define TOP_ISP_EN_MASK_STAT_AWB       (1UL << TOP_ISP_EN_BIT_STAT_AWB   )
#define TOP_VIP_EN_MASK_YUV2RGB        (1UL << TOP_VIP_EN_BIT_YUV2RGB    )
#define TOP_VIP_EN_MASK_CROP           (1UL << TOP_VIP_EN_BIT_CROP       )
#define TOP_VIP_EN_MASK_DSCALE         (1UL << TOP_VIP_EN_BIT_DSCALE     )
#define TOP_VIP_EN_MASK_OSD            (1UL << TOP_VIP_EN_BIT_OSD        )
#define TOP_VIP_EN_MASK_YUV444TO422    (1UL << TOP_VIP_EN_BIT_YUV444TO422)


////////////////////////////////////////////////////////////////////////////

#define ISP_PAD_SINK        0
#define ISP_PAD_SOURCE      1
#define ISP_PAD_SOURCE_1    2
#define ISP_MEDIA_PADS      3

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
    u8 data = isp_read8(isp, XCISP_LITE_CTRL_ADDR_BAYER_DATA);
    return data & 3;
}

static int isp_set_bayer(struct isp_state *isp, u8 bayer)
{
    isp_write8(isp, XCISP_LITE_CTRL_ADDR_BAYER_DATA, bayer & 3);
    return 0;
}

static int isp_get_width(struct isp_state *isp)
{
    u16 data = isp_read16(isp, XCISP_LITE_CTRL_ADDR_WIDTH_DATA);
    return data;
}

static int isp_set_width(struct isp_state *isp, u16 width)
{
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_WIDTH_DATA, width);
    return 0;
}

static int isp_get_height(struct isp_state *isp)
{
    u16 data = isp_read16(isp, XCISP_LITE_CTRL_ADDR_HEIGHT_DATA);
    return data;
}

static int isp_set_height(struct isp_state *isp, u16 height)
{
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_HEIGHT_DATA, height);
    return 0;
}

static int isp_get_top (struct isp_state *isp, struct cisp_lite_top *top)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    *(u32*)top = top_en;
    return 0;
}

static int isp_set_top (struct isp_state *isp, const struct cisp_lite_top *top)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, *(u32*)top);
    dev_info(isp->dev, "TOP enable %08x", *(u32*)top);
    return 0;
}

static int isp_get_dpc (struct isp_state *isp, struct cisp_lite_dpc *dpc)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    u16 thresh = isp_read16(isp, XCISP_LITE_CTRL_ADDR_DPC_THRESHOLD_DATA);
    dpc->enabled   = !!(top_en & TOP_ISP_EN_MASK_DPC);
    dpc->threshold = thresh;
    return 0;
}

static int isp_set_dpc (struct isp_state *isp, const struct cisp_lite_dpc *dpc)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = dpc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DPC) :
        (top_en & ~TOP_ISP_EN_MASK_DPC) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_DPC_THRESHOLD_DATA, dpc->threshold);
    dev_info(isp->dev, "DPC %s threshold %u", dpc->enabled ? "enable":"disable", dpc->threshold);
    return 0;
}

static int isp_get_blc (struct isp_state *isp, struct cisp_lite_blc *blc)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    blc->enabled   = !!(top_en & TOP_ISP_EN_MASK_BLC);
    for (i = 0; i < ARRAY_SIZE(blc->black_val); i++) {
        blc->black_val[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_BLC_BLACK_VAL_BASE + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(blc->mul_coeff); i++) {
        blc->mul_coeff[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_BLC_MUL_COEFF_BASE + i * 2);
    }
    return 0;
}

static int isp_set_blc (struct isp_state *isp, const struct cisp_lite_blc *blc)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = blc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_BLC) :
        (top_en & ~TOP_ISP_EN_MASK_BLC) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(blc->black_val); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_BLC_BLACK_VAL_BASE + i * 2, blc->black_val[i]);
    }
    for (i = 0; i < ARRAY_SIZE(blc->mul_coeff); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_BLC_MUL_COEFF_BASE + i * 2, blc->mul_coeff[i]);
    }
    dev_info(isp->dev, "BLC %s black_val[%u,%u,%u,%u] mul_coeff[%u,%u,%u,%u]",
            blc->enabled ? "enable":"disable",
            blc->black_val[0], blc->black_val[1], blc->black_val[2], blc->black_val[3],
            blc->mul_coeff[0], blc->mul_coeff[1], blc->mul_coeff[2], blc->mul_coeff[3]);
    return 0;
}

static int isp_get_bnr (struct isp_state *isp, struct cisp_lite_bnr *bnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    bnr->enabled = !!(top_en & TOP_ISP_EN_MASK_BNR);
    for (i = 0; i < ARRAY_SIZE(bnr->space_kernel_1); i++) {
        bnr->space_kernel_1[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_1_BASE + i);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->space_kernel_2); i++) {
        bnr->space_kernel_2[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_2_BASE + i);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->color_curve_x); i++) {
        bnr->color_curve_x[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_X_BASE + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->color_curve_y); i++) {
        bnr->color_curve_y[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_Y_BASE + i);
    }
    return 0;
}

static int isp_set_bnr (struct isp_state *isp, const struct cisp_lite_bnr *bnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = bnr->enabled ?
        (top_en |  TOP_ISP_EN_MASK_BNR) :
        (top_en & ~TOP_ISP_EN_MASK_BNR) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(bnr->space_kernel_1); i++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_1_BASE + i, bnr->space_kernel_1[i]);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->space_kernel_2); i++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_BNR_SPACE_KERNEL_2_BASE + i, bnr->space_kernel_2[i]);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->color_curve_x); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_X_BASE + i * 2, bnr->color_curve_x[i]);
    }
    for (i = 0; i < ARRAY_SIZE(bnr->color_curve_y); i++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_BNR_COLOR_CURVE_Y_BASE + i, bnr->color_curve_y[i]);
    }
    dev_info(isp->dev, "BNR %s space_kernel_1 [%u,%u,%u,%u,%u,%u,%u,%u,%u] space_kernel_2 [%u,%u,%u,%u] color_curve_x [%u,%u,%u,%u,%u,%u,%u,%u,%u] color_curve_y [%u,%u,%u,%u,%u,%u,%u,%u,%u]",
            bnr->enabled ? "enable" : "disable",
            bnr->space_kernel_1[0], bnr->space_kernel_1[1], bnr->space_kernel_1[2],
            bnr->space_kernel_1[3], bnr->space_kernel_1[4], bnr->space_kernel_1[5],
            bnr->space_kernel_1[6], bnr->space_kernel_1[7], bnr->space_kernel_1[8],
            bnr->space_kernel_2[0], bnr->space_kernel_2[1],
            bnr->space_kernel_2[2], bnr->space_kernel_2[3],
            bnr->color_curve_x[0], bnr->color_curve_x[1], bnr->color_curve_x[2],
            bnr->color_curve_x[3], bnr->color_curve_x[4], bnr->color_curve_x[5],
            bnr->color_curve_x[6], bnr->color_curve_x[7], bnr->color_curve_x[8],
            bnr->color_curve_y[0], bnr->color_curve_y[1], bnr->color_curve_y[2],
            bnr->color_curve_y[3], bnr->color_curve_y[4], bnr->color_curve_y[5],
            bnr->color_curve_y[6], bnr->color_curve_y[7], bnr->color_curve_y[8]);
    return 0;
}

static int isp_get_dgain (struct isp_state *isp, struct cisp_lite_dgain *dgain)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    dgain->enabled = !!(top_en & TOP_ISP_EN_MASK_DGAIN);
    dgain->gain = isp_read16(isp, XCISP_LITE_CTRL_ADDR_DGAIN_GAIN_DATA);
    return 0;
}

static int isp_set_dgain (struct isp_state *isp, const struct cisp_lite_dgain *dgain)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = dgain->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DGAIN) :
        (top_en & ~TOP_ISP_EN_MASK_DGAIN) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_DGAIN_GAIN_DATA, dgain->gain);
    dev_info(isp->dev, "DGAIN %s gain %u", dgain->enabled ? "enable" : "disable", dgain->gain);
    return 0;
}

static int isp_get_lsc (struct isp_state *isp, struct cisp_lite_lsc *lsc)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    lsc->enabled = !!(top_en & TOP_ISP_EN_MASK_LSC);
    lsc->grid_width = isp_read16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_DATA);
    lsc->grid_height = isp_read16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_DATA);
    lsc->grid_width_mul = isp_read16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_MUL_DATA);
    lsc->grid_width_rshift = isp_read8(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_RSHIFT_DATA);
    lsc->grid_height_mul = isp_read16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_MUL_DATA);
    lsc->grid_height_rshift = isp_read8(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_RSHIFT_DATA);
    for (i = 0; i < ARRAY_SIZE(lsc->grid_gain_table); i++) {
        lsc->grid_gain_table[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_GAIN_TABLE_BASE + i * 2);
    }
    return 0;
}

static int isp_set_lsc (struct isp_state *isp, const struct cisp_lite_lsc *lsc)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = lsc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_LSC) :
        (top_en & ~TOP_ISP_EN_MASK_LSC) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_DATA, lsc->grid_width);
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_DATA, lsc->grid_height);
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_MUL_DATA, lsc->grid_width_mul);
    isp_write8(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_WIDTH_RSHIFT_DATA, lsc->grid_width_rshift);
    isp_write16(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_MUL_DATA, lsc->grid_height_mul);
    isp_write8(isp, XCISP_LITE_CTRL_ADDR_LSC_GRID_HEIGHT_RSHIFT_DATA, lsc->grid_height_rshift);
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
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    demosaic->enabled   = !!(top_en & TOP_ISP_EN_MASK_DEMOSAIC);
    return 0;
}

static int isp_set_demosaic (struct isp_state *isp, const struct cisp_lite_demosaic *demosaic)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = demosaic->enabled ?
        (top_en |  TOP_ISP_EN_MASK_DEMOSAIC) :
        (top_en & ~TOP_ISP_EN_MASK_DEMOSAIC) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    dev_info(isp->dev, "Demosaic %s", demosaic->enabled ? "enable" : "disable");
    return 0;
}

static int isp_get_wb(struct isp_state *isp, struct cisp_lite_wb *wb)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    wb->enabled = !!(top_en & TOP_ISP_EN_MASK_WB);
    for (i = 0; i < ARRAY_SIZE(wb->gain); i++) {
        wb->gain[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_WB_GAIN_BASE + i * 2);
    }
    return 0;
}

static int isp_set_wb(struct isp_state *isp, const struct cisp_lite_wb *wb)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = wb->enabled ?
        (top_en |  TOP_ISP_EN_MASK_WB) :
        (top_en & ~TOP_ISP_EN_MASK_WB) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(wb->gain); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_WB_GAIN_BASE + i * 2, wb->gain[i]);
    }
    dev_info(isp->dev, "WB %s gain [%u,%u,%u]",
            wb->enabled ? "enable" : "disable",
            wb->gain[0], wb->gain[1], wb->gain[2]);
    return 0;
}

static int isp_get_ccm(struct isp_state *isp, struct cisp_lite_ccm *ccm)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    ccm->enabled = !!(top_en & TOP_ISP_EN_MASK_CCM);
    for (i = 0; i < ARRAY_SIZE(ccm->matrix); i++) {
        ccm->matrix[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_CCM_MATRIX_BASE + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(ccm->offset); i++) {
        ccm->offset[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_CCM_OFFSET_BASE + i * 2);
    }
    return 0;
}

static int isp_set_ccm(struct isp_state *isp, const struct cisp_lite_ccm *ccm)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = ccm->enabled ?
        (top_en |  TOP_ISP_EN_MASK_CCM) :
        (top_en & ~TOP_ISP_EN_MASK_CCM) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(ccm->matrix); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_CCM_MATRIX_BASE + i * 2, ccm->matrix[i]);
    }
    for (i = 0; i < ARRAY_SIZE(ccm->offset); i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_CCM_OFFSET_BASE + i * 2, ccm->offset[i]);
    }
    dev_info(isp->dev, "CCM %s matrix [[%d,%d,%d],[%d,%d,%d],[%d,%d,%d]] offset [%d,%d,%d]",
            ccm->enabled ? "enable" : "disable",
            ccm->matrix[0], ccm->matrix[1], ccm->matrix[2],
            ccm->matrix[3], ccm->matrix[4], ccm->matrix[5],
            ccm->matrix[6], ccm->matrix[7], ccm->matrix[8],
            ccm->offset[0], ccm->offset[1], ccm->offset[2]);
    return 0;
}

static int isp_get_gamma(struct isp_state *isp, struct cisp_lite_gamma *gamma)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    gamma->enabled = !!(top_en & TOP_ISP_EN_MASK_GAMMA);
    for (i = 0; i < ARRAY_SIZE(gamma->lut_table); i ++) {
        gamma->lut_table[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_GAMMA_LUT_TABLE_BASE + i);
    }
    return 0;
}

static int isp_set_gamma(struct isp_state *isp, const struct cisp_lite_gamma *gamma)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = gamma->enabled ?
        (top_en |  TOP_ISP_EN_MASK_GAMMA) :
        (top_en & ~TOP_ISP_EN_MASK_GAMMA) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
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
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    csc->enabled = !!(top_en & TOP_ISP_EN_MASK_CSC);
    return 0;
}

static int isp_set_csc(struct isp_state *isp, const struct cisp_lite_csc *csc)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = csc->enabled ?
        (top_en |  TOP_ISP_EN_MASK_CSC) :
        (top_en & ~TOP_ISP_EN_MASK_CSC) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    dev_info(isp->dev, "CSC %s", csc->enabled ? "enable" : "disable");
    return 0;
}

static int isp_get_yuvnr(struct isp_state *isp, struct cisp_lite_yuvnr *yuvnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    yuvnr->enabled = !!(top_en & TOP_ISP_EN_MASK_YUVNR);
    for (i = 0; i < ARRAY_SIZE(yuvnr->space_kernel); i ++) {
        yuvnr->space_kernel[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_YNR_SPACE_KERNEL_BASE + i);
    }
    for (i = 0; i < ARRAY_SIZE(yuvnr->color_curve_x); i ++) {
        yuvnr->color_curve_x[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_X_BASE + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(yuvnr->color_curve_y); i ++) {
        yuvnr->color_curve_y[i] = isp_read8(isp, XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_Y_BASE + i);
    }
    yuvnr->cnr_nr_level = isp_read8(isp, XCISP_LITE_CTRL_ADDR_YNR_CNR_LEVEL_DATA);
    return 0;
}

static int isp_set_yuvnr(struct isp_state *isp, const struct cisp_lite_yuvnr *yuvnr)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = yuvnr->enabled ?
        (top_en |  TOP_ISP_EN_MASK_YUVNR) :
        (top_en & ~TOP_ISP_EN_MASK_YUVNR) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(yuvnr->space_kernel); i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_YNR_SPACE_KERNEL_BASE + i, yuvnr->space_kernel[i]);
    }
    for (i = 0; i < ARRAY_SIZE(yuvnr->color_curve_x); i ++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_X_BASE + i * 2, yuvnr->color_curve_x[i]);
    }
    for (i = 0; i < ARRAY_SIZE(yuvnr->color_curve_y); i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_YNR_COLOR_CURVE_Y_BASE + i, yuvnr->color_curve_y[i]);
    }
    isp_write8(isp, XCISP_LITE_CTRL_ADDR_YNR_CNR_LEVEL_DATA, yuvnr->cnr_nr_level);
    dev_info(isp->dev, "YUVNR %s color_curve_x [%u,%u,%u,%u,%u,%u,%u,%u,%u] color_curve_y [%u,%u,%u,%u,%u,%u,%u,%u,%u]",
            yuvnr->enabled ? "enable" : "disable",
            yuvnr->color_curve_x[0], yuvnr->color_curve_x[1], yuvnr->color_curve_x[2],
            yuvnr->color_curve_x[3], yuvnr->color_curve_x[4], yuvnr->color_curve_x[5],
            yuvnr->color_curve_x[6], yuvnr->color_curve_x[7], yuvnr->color_curve_x[8],
            yuvnr->color_curve_y[0], yuvnr->color_curve_y[1], yuvnr->color_curve_y[2],
            yuvnr->color_curve_y[3], yuvnr->color_curve_y[4], yuvnr->color_curve_y[5],
            yuvnr->color_curve_y[6], yuvnr->color_curve_y[7], yuvnr->color_curve_y[8]);
    for (i = 0; i < 7; i ++) {
        dev_info(isp->dev, "YUVNR space_kernel %u [%u,%u,%u,%u,%u,%u,%u]", i * 7,
                    yuvnr->space_kernel[i*7 + 0],
                    yuvnr->space_kernel[i*7 + 1],
                    yuvnr->space_kernel[i*7 + 2],
                    yuvnr->space_kernel[i*7 + 3],
                    yuvnr->space_kernel[i*7 + 4],
                    yuvnr->space_kernel[i*7 + 5],
                    yuvnr->space_kernel[i*7 + 6]);
    }
    return 0;
}

static int isp_get_ee(struct isp_state *isp, struct cisp_lite_ee *ee)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    ee->enabled = !!(top_en & TOP_ISP_EN_MASK_EE);
    ee->strength = isp_read8(isp, XCISP_LITE_CTRL_ADDR_EE_STRENGTH_DATA);
    return 0;
}

static int isp_set_ee(struct isp_state *isp, const struct cisp_lite_ee *ee)
{
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = ee->enabled ?
        (top_en |  TOP_ISP_EN_MASK_EE) :
        (top_en & ~TOP_ISP_EN_MASK_EE) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    isp_write8(isp, XCISP_LITE_CTRL_ADDR_EE_STRENGTH_DATA, ee->strength);
    dev_info(isp->dev, "EE %s strength %u", ee->enabled ? "enable" : "disable", ee->strength);
    return 0;
}

static int isp_get_stat_ae_cfg(struct isp_state *isp, struct cisp_lite_stat_ae_cfg *ae_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    ae_cfg->enabled = !!(top_en & TOP_ISP_EN_MASK_STAT_AE);
    for (i = 0; i < ARRAY_SIZE(ae_cfg->rect); i ++) {
        ae_cfg->rect[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_RECT_BASE + i * 2);
    }
    return 0;
}

static int isp_set_stat_ae_cfg(struct isp_state *isp, const struct cisp_lite_stat_ae_cfg *ae_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = ae_cfg->enabled ?
        (top_en |  TOP_ISP_EN_MASK_STAT_AE) :
        (top_en & ~TOP_ISP_EN_MASK_STAT_AE) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(ae_cfg->rect); i ++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_RECT_BASE + i * 2, ae_cfg->rect[i]);
    }
    dev_info(isp->dev, "CFG_AE %s rect [%u,%u,%u,%u]",
            ae_cfg->enabled ? "enable" : "disable",
            ae_cfg->rect[0], ae_cfg->rect[1], ae_cfg->rect[2], ae_cfg->rect[3]);
    return 0;
}

static int isp_get_stat_awb_cfg(struct isp_state *isp, struct cisp_lite_stat_awb_cfg *awb_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    awb_cfg->enabled = !!(top_en & TOP_ISP_EN_MASK_STAT_AWB);
    for (i = 0; i < ARRAY_SIZE(awb_cfg->rect); i ++) {
        awb_cfg->rect[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_RECT_BASE + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->min_val); i ++) {
        awb_cfg->min_val[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_MIN_VAL_BASE + i * 2);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->max_val); i ++) {
        awb_cfg->max_val[i] = isp_read16(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_MAX_VAL_BASE + i * 2);
    }
    return 0;
}

static int isp_set_stat_awb_cfg(struct isp_state *isp, const struct cisp_lite_stat_awb_cfg *awb_cfg)
{
    u32 i;
    u32 top_en = isp_read32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA);
    top_en = awb_cfg->enabled ?
        (top_en |  TOP_ISP_EN_MASK_STAT_AWB) :
        (top_en & ~TOP_ISP_EN_MASK_STAT_AWB) ;
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_ENABLE_DATA, top_en);
    for (i = 0; i < ARRAY_SIZE(awb_cfg->rect); i ++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_RECT_BASE + i * 2, awb_cfg->rect[i]);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->min_val); i ++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_MIN_VAL_BASE + i * 2, awb_cfg->min_val[i]);
    }
    for (i = 0; i < ARRAY_SIZE(awb_cfg->max_val); i ++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_MAX_VAL_BASE + i * 2, awb_cfg->max_val[i]);
    }
    dev_info(isp->dev, "CFG_AWB %s rect [%u,%u,%u,%u] R [%u,%u] G [%u,%u], B [%u,%u]",
            awb_cfg->enabled ? "enable" : "disable",
            awb_cfg->rect[0], awb_cfg->rect[1], awb_cfg->rect[2], awb_cfg->rect[3],
            awb_cfg->min_val[0], awb_cfg->max_val[0],
            awb_cfg->min_val[1], awb_cfg->max_val[1],
            awb_cfg->min_val[2], awb_cfg->max_val[2]);
    return 0;
}

static int isp_get_stat_ae_result(struct isp_state *isp, struct cisp_lite_stat_ae_result *ae_result)
{
    u32 i;
    for (i = 0; i < ARRAY_SIZE(ae_result->cnt); i++) {
        ae_result->cnt[i]  = isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_CNT_BASE + i * 8);
        ae_result->cnt[i] |= (u64)isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_CNT_BASE + i * 8 + 4) << 32;
    }
    for (i = 0; i < ARRAY_SIZE(ae_result->sum); i++) {
        ae_result->sum[i]  = isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_SUM_BASE + i * 8);
        ae_result->sum[i] |= (u64)isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AE_OUT_SUM_BASE + i * 8 + 4) << 32;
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
        awb_result->cnt[i]  = isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_CNT_BASE + i * 8);
        awb_result->cnt[i] |= (u64)isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_CNT_BASE + i * 8 + 4) << 32;
    }
    for (i = 0; i < ARRAY_SIZE(awb_result->sum); i++) {
        awb_result->sum[i]  = isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_SUM_BASE + i * 8);
        awb_result->sum[i] |= (u64)isp_read32(isp, XCISP_LITE_CTRL_ADDR_STAT_AWB_OUT_SUM_BASE + i * 8 + 4) << 32;
    }
    return 0;
}

static int isp_set_vip_enable(struct isp_state *isp, u32 enable)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_VIP_ENABLE_DATA, enable);
    return 0;
}

static int isp_set_crop_rect(struct isp_state *isp, const u16 rect[4])
{
    u32 i;
    for (i = 0; i < 4; i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_CROP_RECT_BASE + i * 2, rect[i]);
    }
    return 0;
}

static int isp_set_dscale_mode(struct isp_state *isp, const u8 dscale_h, const u8 dscale_v)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_DSCALE_H_DATA, dscale_h & 3);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_DSCALE_V_DATA, dscale_v & 3);
    return 0;
}

static int isp_set_osd(struct isp_state *isp, const u8 *bitmap, unsigned size, const u16 rect[4], u32 color_fg, unsigned color_bg, unsigned blend)
{
    u32 i;
    for (i = 0; i < size; i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_OSD_RAM_BASE + i, bitmap[i]);
    }
    for (i = 0; i < 4; i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_OSD_RECT_BASE + i * 2, rect[i]);
    }
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_OSD_COLOR_FG_DATA, color_fg);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_OSD_COLOR_BG_DATA, color_bg);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_OSD_BLEND_DATA, blend);
    return 0;
}

// static int isp_set_yuv444to422_mode(struct isp_state *isp, const u8 mode)
// {
//     isp_write32(isp, XCISP_LITE_CTRL_ADDR_YUV444TO422_MODE_DATA, mode & 3);
//     return 0;
// }

static int isp_set_vip_enable_1(struct isp_state *isp, u32 enable)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_VIP_ENABLE_1_DATA, enable);
    return 0;
}

static int isp_set_crop_rect_1(struct isp_state *isp, const u16 rect[4])
{
    u32 i;
    for (i = 0; i < 4; i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_CROP_RECT_1_BASE + i * 2, rect[i]);
    }
    return 0;
}

static int isp_set_dscale_mode_1(struct isp_state *isp, const u8 dscale_h, const u8 dscale_v)
{
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_DSCALE_H_1_DATA, dscale_h & 3);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_DSCALE_V_1_DATA, dscale_v & 3);
    return 0;
}

static int isp_set_osd_1(struct isp_state *isp, const u8 *bitmap, unsigned size, const u16 rect[4], u32 color_fg, unsigned color_bg, unsigned blend)
{
    u32 i;
    for (i = 0; i < size; i ++) {
        isp_write8(isp, XCISP_LITE_CTRL_ADDR_OSD_RAM_1_BASE + i, bitmap[i]);
    }
    for (i = 0; i < 4; i++) {
        isp_write16(isp, XCISP_LITE_CTRL_ADDR_OSD_RECT_1_BASE + i * 2, rect[i]);
    }
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_OSD_COLOR_FG_1_DATA, color_fg);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_OSD_COLOR_BG_1_DATA, color_bg);
    isp_write32(isp, XCISP_LITE_CTRL_ADDR_OSD_BLEND_1_DATA, blend);
    return 0;
}

// static int isp_set_yuv444to422_mode_1(struct isp_state *isp, const u8 mode)
// {
//     isp_write32(isp, XCISP_LITE_CTRL_ADDR_YUV444TO422_MODE_1_DATA, mode & 3);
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
static struct cisp_lite_blc cfg_blc = {
    .enabled = 0,
    .black_val = {160,160,160,160},
    .mul_coeff = {266,266,266,266}
};
static struct cisp_lite_bnr cfg_bnr = {
    .enabled = 0,
    .space_kernel_1 = {25,27,25,27,31,27,25,27,25},
    .space_kernel_2 = {29,29,29,29},
    .color_curve_x = {10,20,40,80,100,150,200,300,400},
    .color_curve_y = {25,15,7,3,1,0,0,0,0}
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
    .offset = {0, 0, 0}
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
    .space_kernel = {28,29,29,30,29,29,28,29,30,30,30,30,30,29,29,30,31,31,31,30,29,30,30,31,31,31,30,30,29,30,31,31,31,30,29,29,30,30,30,30,30,29,28,29,29,30,29,29,28},
    .color_curve_x = {6,12,18,24,30,36,42,48,54},
    .color_curve_y = {25,20,16,12,8,5,3,1,1},
    .cnr_nr_level = 4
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
    .max_val = {4095, 4095, 4095}
};

// init default params
static int isp_hw_init_default(struct isp_state *isp)
{
    isp_enable_auto_restart(isp, 1);
    isp_set_dpc(isp, &cfg_dpc);
    isp_set_blc(isp, &cfg_blc);
    isp_set_bnr(isp, &cfg_bnr);
    isp_set_dgain(isp, &cfg_dgain);
    isp_set_lsc(isp, &cfg_lsc);
    isp_set_demosaic(isp, &cfg_demosaic);
    isp_set_wb(isp, &cfg_wb);
    isp_set_ccm(isp, &cfg_ccm);
    isp_set_gamma(isp, &cfg_gamma);
    isp_set_csc(isp, &cfg_csc);
    isp_set_yuvnr(isp, &cfg_yuvnr);
    isp_set_ee(isp, &cfg_ee);
    isp_set_stat_ae_cfg(isp, &cfg_stat_ae);
    isp_set_stat_awb_cfg(isp, &cfg_stat_awb);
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
    case V4L2_CID_USER_CISP_LITE_BLC:
        ret = isp_get_blc(isp, (struct cisp_lite_blc*)ctrl->p_new.p_u8);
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
    case V4L2_CID_USER_CISP_LITE_GAMMA:
        ret = isp_get_gamma(isp, (struct cisp_lite_gamma*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_CSC:
        ret = isp_get_csc(isp, (struct cisp_lite_csc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_YUVNR:
        ret = isp_get_yuvnr(isp, (struct cisp_lite_yuvnr*)ctrl->p_new.p_u8);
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
    case V4L2_CID_USER_CISP_LITE_BLC:
        ret = isp_set_blc(isp, (struct cisp_lite_blc*)ctrl->p_new.p_u8);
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
    case V4L2_CID_USER_CISP_LITE_GAMMA:
        ret = isp_set_gamma(isp, (struct cisp_lite_gamma*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_CSC:
        ret = isp_set_csc(isp, (struct cisp_lite_csc*)ctrl->p_new.p_u8);
        break;
    case V4L2_CID_USER_CISP_LITE_YUVNR:
        ret = isp_set_yuvnr(isp, (struct cisp_lite_yuvnr*)ctrl->p_new.p_u8);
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
        .name    = "BLC",
        .id    = V4L2_CID_USER_CISP_LITE_BLC,
        .size    = sizeof(struct cisp_lite_blc),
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
    u8  dscale_h = 0, dscale_v = 0;
    u8  dscale_h_1 = 0, dscale_v_1 = 0;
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
    if (in_width >= out_width * 2 && in_height >= out_height * 2) {
        vip_en |= TOP_VIP_EN_MASK_DSCALE;
        dscale_h = 0;
        dscale_v = 0;
        if (in_width > out_width * 2 || in_height > out_height * 2) {
            vip_en |= TOP_VIP_EN_MASK_CROP;
            out_crop[0] = (in_width - out_width * 2) / 2 / 4 * 4;
            out_crop[1] = (in_height - out_height * 2) / 2;
            out_crop[2] = out_width * 2;
            out_crop[3] = out_height * 2;
        }
    } else {
        if (in_width > out_width || in_height > out_height) {
            vip_en |= TOP_VIP_EN_MASK_CROP;
            out_crop[0] = (in_width - out_width) / 2 / 4 * 4;
            out_crop[1] = (in_height - out_height) / 2;
            out_crop[2] = out_width;
            out_crop[3] = out_height;
        }
    }

    if (out_code_1 == MEDIA_BUS_FMT_RBG888_1X24) {
        vip_en_1 |= TOP_VIP_EN_MASK_YUV2RGB;
    } else {
        vip_en_1 |= TOP_VIP_EN_MASK_YUV444TO422;
    }
    if (in_width >= out_width_1 * 2 && in_height >= out_height_1 * 2) {
        vip_en_1 |= TOP_VIP_EN_MASK_DSCALE;
        dscale_h_1 = 0;
        dscale_v_1 = 0;
        if (in_width > out_width_1 * 2 || in_height > out_height_1 * 2) {
            vip_en_1 |= TOP_VIP_EN_MASK_CROP;
            out_crop_1[0] = (in_width - out_width_1 * 2) / 2 / 4 * 4;
            out_crop_1[1] = (in_height - out_height_1 * 2) / 2;
            out_crop_1[2] = out_width_1 * 2;
            out_crop_1[3] = out_height_1 * 2;
        }
    } else {
        if (in_width > out_width_1 || in_height > out_height_1) {
            vip_en_1 |= TOP_VIP_EN_MASK_CROP;
            out_crop_1[0] = (in_width - out_width_1) / 2 / 4 * 4;
            out_crop_1[1] = (in_height - out_height_1) / 2;
            out_crop_1[2] = out_width_1;
            out_crop_1[3] = out_height_1;
        }
    }

    isp_set_bayer(isp, in_bayer);
    isp_set_width(isp, in_width);
    isp_set_height(isp, in_height);

    isp_set_vip_enable(isp, vip_en);
    isp_set_crop_rect(isp, out_crop);
    isp_set_dscale_mode(isp, dscale_h, dscale_v);
    isp_set_osd(isp, osd_bitmap, sizeof(osd_bitmap), osd_rect, osd_color_fg, osd_color_bg, osd_blend);
    isp_set_vip_enable_1(isp, vip_en_1);
    isp_set_crop_rect_1(isp, out_crop_1);
    isp_set_dscale_mode_1(isp, dscale_h_1, dscale_v_1);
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
    isp_get_blc(isp, &cfg_blc);
    isp_get_bnr(isp, &cfg_bnr);
    isp_get_dgain(isp, &cfg_dgain);
    isp_get_lsc(isp, &cfg_lsc);
    isp_get_demosaic(isp, &cfg_demosaic);
    isp_get_wb(isp, &cfg_wb);
    isp_get_ccm(isp, &cfg_ccm);
    isp_get_gamma(isp, &cfg_gamma);
    isp_get_csc(isp, &cfg_csc);
    isp_get_yuvnr(isp, &cfg_yuvnr);
    isp_get_ee(isp, &cfg_ee);
    isp_get_stat_ae_cfg(isp, &cfg_stat_ae);
    isp_get_stat_awb_cfg(isp, &cfg_stat_awb);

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
    isp_set_blc(isp, &cfg_blc);
    isp_set_bnr(isp, &cfg_bnr);
    isp_set_dgain(isp, &cfg_dgain);
    isp_set_lsc(isp, &cfg_lsc);
    isp_set_demosaic(isp, &cfg_demosaic);
    isp_set_wb(isp, &cfg_wb);
    isp_set_ccm(isp, &cfg_ccm);
    isp_set_gamma(isp, &cfg_gamma);
    isp_set_csc(isp, &cfg_csc);
    isp_set_yuvnr(isp, &cfg_yuvnr);
    isp_set_ee(isp, &cfg_ee);
    isp_set_stat_ae_cfg(isp, &cfg_stat_ae);
    isp_set_stat_awb_cfg(isp, &cfg_stat_awb);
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

    if (fmt->pad == ISP_PAD_SINK) {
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

    fmt->format = *set_fmt;

unlock_set_format:
    mutex_unlock(&isp->lock);

    return ret;
}

static int isp_enum_mbus_code(struct v4l2_subdev *sd, struct v4l2_subdev_state *sd_state, struct v4l2_subdev_mbus_code_enum *code)
{
    // struct isp_state *isp = to_ispstate(sd);

    if (code->pad == ISP_PAD_SINK && code->index < ARRAY_SIZE(snk_pad_fmts)) {
        code->code = snk_pad_fmts[code->index];
    } else if (code->pad == ISP_PAD_SOURCE && code->index < ARRAY_SIZE(src_pad_fmts)) {
        code->code = src_pad_fmts[code->index];
    } else if (code->pad == ISP_PAD_SOURCE_1 && code->index < ARRAY_SIZE(src_pad_fmts_1)) {
        code->code = src_pad_fmts_1[code->index];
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

    if (fse->pad == ISP_PAD_SINK) {
        fse->min_width  = 64;
        fse->min_height = 64;
        fse->max_width  = 4096;
        fse->max_height = 4096;
    } else if (fse->pad == ISP_PAD_SOURCE) {
        fse->min_width  = 64;
        fse->min_height = 64;
        fse->max_width  = isp->pad_format[ISP_PAD_SINK].width;
        fse->max_height = isp->pad_format[ISP_PAD_SINK].height;
    } else if (fse->pad == ISP_PAD_SOURCE_1) {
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
    isp->pads[ISP_PAD_SOURCE].flags = MEDIA_PAD_FL_SOURCE;
    isp->pads[ISP_PAD_SOURCE_1].flags = MEDIA_PAD_FL_SOURCE;
    isp->pad_format[ISP_PAD_SINK].code = snk_pad_fmts[0];
    isp->pad_format[ISP_PAD_SINK].field = V4L2_FIELD_NONE;
    isp->pad_format[ISP_PAD_SINK].colorspace = V4L2_COLORSPACE_RAW;
    isp->pad_format[ISP_PAD_SINK].width = 3840;
    isp->pad_format[ISP_PAD_SINK].height = 2160;
    isp->pad_format[ISP_PAD_SOURCE] = isp->pad_format[ISP_PAD_SINK];
    isp->pad_format[ISP_PAD_SOURCE].code = src_pad_fmts[0];
    isp->pad_format[ISP_PAD_SOURCE].colorspace = V4L2_COLORSPACE_SMPTE170M; //XXX
    isp->pad_format[ISP_PAD_SOURCE].ycbcr_enc = V4L2_YCBCR_ENC_601; //XXX
    isp->pad_format[ISP_PAD_SOURCE_1] = isp->pad_format[ISP_PAD_SINK];
    isp->pad_format[ISP_PAD_SOURCE_1].code = src_pad_fmts[0];
    isp->pad_format[ISP_PAD_SOURCE_1].colorspace = V4L2_COLORSPACE_SMPTE170M; //XXX
    isp->pad_format[ISP_PAD_SOURCE_1].ycbcr_enc = V4L2_YCBCR_ENC_601; //XXX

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
