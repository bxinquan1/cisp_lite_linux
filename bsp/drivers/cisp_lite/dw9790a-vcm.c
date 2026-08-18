// SPDX-License-Identifier: GPL-2.0
// Copyright (C) 2018 Intel Corporation
// Adapted from dw9807-vcm.c for Dongwoon DW9790A

#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>

#define DW9790A_MAX_FOCUS_POS	1023
/*
 * This sets the minimum granularity for the focus positions.
 * A value of 1 gives maximum accuracy for a desired focus position.
 */
#define DW9790A_FOCUS_STEPS	1
/*
 * This acts as the minimum granularity of lens movement.
 * Keep this value power of 2, so the control steps can be
 * uniformly adjusted for gradual lens movement, with desired
 * number of control steps.
 */
#define DW9790A_CTRL_STEPS	16
#define DW9790A_CTRL_DELAY_US	1000

#define DW9790A_CTL_ADDR		0x02
#define DW9790A_CTL_START		0x00
#define DW9790A_CTL_POWER_DOWN		0x01
/*
 * DW9790A DAC is a 16-bit value at 0x03~0x04.
 * focus_pos (10-bit) occupies bits [15:6]: word = focus_pos << 6
 */
#define DW9790A_MSB_ADDR		0x03
#define DW9790A_LSB_ADDR		0x04
#define DW9790A_POS_SHIFT		6

struct dw9790a_device {
	struct v4l2_ctrl_handler ctrls_vcm;
	struct v4l2_subdev sd;
	struct v4l2_device v4l2_dev;
	u16 current_val;
};

static inline struct dw9790a_device *sd_to_dw9790a_vcm(
					struct v4l2_subdev *subdev)
{
	return container_of(subdev, struct dw9790a_device, sd);
}

static int dw9790a_set_dac(struct i2c_client *client, u16 data)
{
	u16 word = (data & DW9790A_MAX_FOCUS_POS) << DW9790A_POS_SHIFT;
	const char tx_data[3] = {
		DW9790A_MSB_ADDR, (word >> 8) & 0xff, word & 0xff
	};
	int ret;

	/* Write VCM position to registers 0x03~0x04, bits [15:6] */
	ret = i2c_master_send(client, tx_data, sizeof(tx_data));
	if (ret < 0) {
		dev_err(&client->dev,
			"I2C write DAC fail ret=%d\n", ret);
		return ret;
	}

	return 0;
}

static int dw9790a_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct dw9790a_device *dev_vcm = container_of(ctrl->handler,
		struct dw9790a_device, ctrls_vcm);

	if (ctrl->id == V4L2_CID_FOCUS_ABSOLUTE) {
		struct i2c_client *client = v4l2_get_subdevdata(&dev_vcm->sd);

		dev_vcm->current_val = ctrl->val;
		return dw9790a_set_dac(client, ctrl->val);
	}

	return -EINVAL;
}

static const struct v4l2_ctrl_ops dw9790a_vcm_ctrl_ops = {
	.s_ctrl = dw9790a_set_ctrl,
};

static int dw9790a_open(struct v4l2_subdev *sd, struct v4l2_subdev_fh *fh)
{
	return pm_runtime_resume_and_get(sd->dev);
}

static int dw9790a_close(struct v4l2_subdev *sd, struct v4l2_subdev_fh *fh)
{
	pm_runtime_put(sd->dev);

	return 0;
}

static const struct v4l2_subdev_internal_ops dw9790a_int_ops = {
	.open = dw9790a_open,
	.close = dw9790a_close,
};

static const struct v4l2_subdev_ops dw9790a_ops = { };

static void dw9790a_subdev_cleanup(struct dw9790a_device *dw9790a_dev)
{
	v4l2_device_unregister(&dw9790a_dev->v4l2_dev);
	v4l2_ctrl_handler_free(&dw9790a_dev->ctrls_vcm);
	media_entity_cleanup(&dw9790a_dev->sd.entity);
}

static int dw9790a_init_controls(struct dw9790a_device *dev_vcm)
{
	struct v4l2_ctrl_handler *hdl = &dev_vcm->ctrls_vcm;
	const struct v4l2_ctrl_ops *ops = &dw9790a_vcm_ctrl_ops;
	struct i2c_client *client = v4l2_get_subdevdata(&dev_vcm->sd);

	v4l2_ctrl_handler_init(hdl, 1);

	v4l2_ctrl_new_std(hdl, ops, V4L2_CID_FOCUS_ABSOLUTE,
			  0, DW9790A_MAX_FOCUS_POS, DW9790A_FOCUS_STEPS, 0);

	dev_vcm->sd.ctrl_handler = hdl;
	if (hdl->error) {
		dev_err(&client->dev, "%s fail error: 0x%x\n",
			__func__, hdl->error);
		return hdl->error;
	}

	return 0;
}

static int dw9790a_probe(struct i2c_client *client)
{
	struct dw9790a_device *dw9790a_dev;
	int rval;

	dw9790a_dev = devm_kzalloc(&client->dev, sizeof(*dw9790a_dev),
				   GFP_KERNEL);
	if (dw9790a_dev == NULL)
		return -ENOMEM;

	v4l2_i2c_subdev_init(&dw9790a_dev->sd, client, &dw9790a_ops);
	dw9790a_dev->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	dw9790a_dev->sd.internal_ops = &dw9790a_int_ops;

	rval = dw9790a_init_controls(dw9790a_dev);
	if (rval)
		goto err_cleanup;

	rval = media_entity_pads_init(&dw9790a_dev->sd.entity, 0, NULL);
	if (rval < 0)
		goto err_cleanup;

	dw9790a_dev->sd.entity.function = MEDIA_ENT_F_LENS;

	/*
	 * Register a local v4l2_device and create /dev/v4l-subdevX here.
	 * v4l2_async_register_subdev() only parks the subdev on the async
	 * waiting list; a CSI/ISP notifier must bind it before a node appears.
	 * This platform does not bind the lens that way.
	 */
	rval = v4l2_device_register(&client->dev, &dw9790a_dev->v4l2_dev);
	if (rval)
		goto err_cleanup;

	rval = v4l2_device_register_subdev(&dw9790a_dev->v4l2_dev,
					   &dw9790a_dev->sd);
	if (rval)
		goto err_v4l2;

	rval = v4l2_device_register_subdev_nodes(&dw9790a_dev->v4l2_dev);
	if (rval)
		goto err_subdev;

	pm_runtime_set_active(&client->dev);
	pm_runtime_enable(&client->dev);
	pm_runtime_idle(&client->dev);

	dev_info(&client->dev, "DW9790A VCM registered\n");
	return 0;

err_subdev:
	v4l2_device_unregister_subdev(&dw9790a_dev->sd);
err_v4l2:
	v4l2_device_unregister(&dw9790a_dev->v4l2_dev);
err_cleanup:
	v4l2_ctrl_handler_free(&dw9790a_dev->ctrls_vcm);
	media_entity_cleanup(&dw9790a_dev->sd.entity);

	return rval;
}

static int dw9790a_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct dw9790a_device *dw9790a_dev = sd_to_dw9790a_vcm(sd);

	pm_runtime_disable(&client->dev);

	dw9790a_subdev_cleanup(dw9790a_dev);

	return 0;
}

/*
 * This function sets the vcm position, so it consumes least current
 * The lens position is gradually moved in units of DW9790A_CTRL_STEPS,
 * to make the movements smoothly.
 */
static int __maybe_unused dw9790a_vcm_suspend(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct dw9790a_device *dw9790a_dev = sd_to_dw9790a_vcm(sd);
	const char tx_data[2] = { DW9790A_CTL_ADDR, DW9790A_CTL_POWER_DOWN };
	int ret, val;

	for (val = dw9790a_dev->current_val & ~(DW9790A_CTRL_STEPS - 1);
	     val >= 0; val -= DW9790A_CTRL_STEPS) {
		ret = dw9790a_set_dac(client, val);
		if (ret)
			dev_err_once(dev, "%s I2C failure: %d", __func__, ret);
		usleep_range(DW9790A_CTRL_DELAY_US, DW9790A_CTRL_DELAY_US + 10);
	}

	/* Power down */
	ret = i2c_master_send(client, tx_data, sizeof(tx_data));
	if (ret < 0) {
		dev_err(&client->dev, "I2C write CTL fail ret = %d\n", ret);
		return ret;
	}

	return 0;
}

/*
 * This function sets the vcm position to the value set by the user
 * through v4l2_ctrl_ops s_ctrl handler
 * The lens position is gradually moved in units of DW9790A_CTRL_STEPS,
 * to make the movements smoothly.
 */
static int __maybe_unused dw9790a_vcm_resume(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct dw9790a_device *dw9790a_dev = sd_to_dw9790a_vcm(sd);
	const char tx_data[2] = { DW9790A_CTL_ADDR, DW9790A_CTL_START };
	int ret, val;

	/* Power on / start */
	ret = i2c_master_send(client, tx_data, sizeof(tx_data));
	if (ret < 0) {
		dev_err(&client->dev, "I2C write CTL fail ret = %d\n", ret);
		return ret;
	}

	for (val = dw9790a_dev->current_val % DW9790A_CTRL_STEPS;
	     val < dw9790a_dev->current_val + DW9790A_CTRL_STEPS - 1;
	     val += DW9790A_CTRL_STEPS) {
		ret = dw9790a_set_dac(client, val);
		if (ret)
			dev_err_ratelimited(dev, "%s I2C failure: %d",
						__func__, ret);
		usleep_range(DW9790A_CTRL_DELAY_US, DW9790A_CTRL_DELAY_US + 10);
	}

	return 0;
}

static const struct of_device_id dw9790a_of_table[] = {
	{ .compatible = "dongwoon,dw9790a-vcm" },
	{ .compatible = "dongwoon,dw9790a" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, dw9790a_of_table);

static const struct dev_pm_ops dw9790a_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(dw9790a_vcm_suspend, dw9790a_vcm_resume)
	SET_RUNTIME_PM_OPS(dw9790a_vcm_suspend, dw9790a_vcm_resume, NULL)
};

static struct i2c_driver dw9790a_i2c_driver = {
	.driver = {
		.name = "dw9790a",
		.pm = &dw9790a_pm_ops,
		.of_match_table = dw9790a_of_table,
	},
	.probe_new = dw9790a_probe,
	.remove = dw9790a_remove,
};

module_i2c_driver(dw9790a_i2c_driver);

MODULE_AUTHOR("Xinquan Bian");
MODULE_DESCRIPTION("DW9790A VCM driver");
MODULE_LICENSE("GPL v2");
