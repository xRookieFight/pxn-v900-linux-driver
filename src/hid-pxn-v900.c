// SPDX-License-Identifier: GPL-2.0
/*
 * HID driver for PXN V900 wired racing wheel
 *
 * Copyright (c) 2026 xRookieFight
 */

#include <linux/device.h>
#include <linux/hid.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/usb.h>

#include "hid-ids-pxn.h"

#define PXN_V900_REPORT_LEN	8
#define PXN_V900_FF_REPORT_LEN	8
#define PXN_V900_FF_REPORT_ID	0x01

/* OUT report layout used for force feedback on endpoint 0x02 */
struct pxn_v900_ff_report {
	u8 report_id;
	u8 cmd;
	u8 strong;
	u8 weak;
	u8 reserved[4];
} __packed;

struct pxn_v900 {
	struct hid_device *hdev;
	struct input_dev *input;
	struct pxn_v900_ff_report *ff;
	dma_addr_t ff_dma;
	bool ff_ready;
};

/*
 * Minimal joystick report descriptor used as a fallback when the device
 * exposes a missing or malformed descriptor. Layout matches the 8 byte IN
 * report: steering (16 bit), throttle (8 bit), brake (8 bit), 16 buttons.
 */
static const u8 pxn_v900_rdesc_fallback[] = {
	0x05, 0x01,		/* Usage Page (Generic Desktop)		*/
	0x09, 0x04,		/* Usage (Joystick)			*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x09, 0x01,		/*   Usage (Pointer)			*/
	0xa1, 0x00,		/*   Collection (Physical)		*/
	0x09, 0x30,		/*     Usage (X)			*/
	0x15, 0x00,		/*     Logical Minimum (0)		*/
	0x26, 0xff, 0xff,	/*     Logical Maximum (65535)		*/
	0x75, 0x10,		/*     Report Size (16)			*/
	0x95, 0x01,		/*     Report Count (1)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x09, 0x32,		/*     Usage (Z)			*/
	0x09, 0x35,		/*     Usage (Rz)			*/
	0x15, 0x00,		/*     Logical Minimum (0)		*/
	0x26, 0xff, 0x00,	/*     Logical Maximum (255)		*/
	0x75, 0x08,		/*     Report Size (8)			*/
	0x95, 0x02,		/*     Report Count (2)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0xc0,			/*   End Collection			*/
	0x05, 0x09,		/*   Usage Page (Button)		*/
	0x19, 0x01,		/*   Usage Minimum (1)			*/
	0x29, 0x10,		/*   Usage Maximum (16)			*/
	0x15, 0x00,		/*   Logical Minimum (0)		*/
	0x25, 0x01,		/*   Logical Maximum (1)		*/
	0x75, 0x01,		/*   Report Size (1)			*/
	0x95, 0x10,		/*   Report Count (16)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0xc0			/* End Collection			*/
};

static const u8 *pxn_v900_report_fixup(struct hid_device *hdev, u8 *rdesc,
				       unsigned int *rsize)
{
	if (!rdesc || *rsize < 8) {
		hid_info(hdev, "report descriptor missing or too small (%u), using fallback\n",
			 *rsize);
		*rsize = sizeof(pxn_v900_rdesc_fallback);
		return pxn_v900_rdesc_fallback;
	}

	return rdesc;
}

static int pxn_v900_input_mapping(struct hid_device *hdev,
				  struct hid_input *hi,
				  struct hid_field *field,
				  struct hid_usage *usage,
				  unsigned long **bit, int *max)
{
	if ((usage->hid & HID_USAGE_PAGE) != HID_UP_GENDESK)
		return 0;

	switch (usage->hid & HID_USAGE) {
	case 0x30:
		hid_map_usage(hi, usage, bit, max, EV_ABS, ABS_X);
		return 1;
	case 0x32:
		hid_map_usage(hi, usage, bit, max, EV_ABS, ABS_Z);
		return 1;
	case 0x35:
		hid_map_usage(hi, usage, bit, max, EV_ABS, ABS_RZ);
		return 1;
	}

	return 0;
}

static void pxn_v900_set_abs(struct input_dev *input, int code, int max)
{
	int fuzz = max / 256;
	int flat = max / 64;

	input_set_abs_params(input, code, 0, max, fuzz, flat);
}

static int pxn_v900_input_configured(struct hid_device *hdev,
				     struct hid_input *hi)
{
	struct pxn_v900 *drv = hid_get_drvdata(hdev);
	struct input_dev *input = hi->input;

	drv->input = input;

	pxn_v900_set_abs(input, ABS_X, 65535);
	pxn_v900_set_abs(input, ABS_Z, 255);
	pxn_v900_set_abs(input, ABS_RZ, 255);

	return 0;
}

static int pxn_v900_ff_play(struct input_dev *dev, void *data,
			    struct ff_effect *effect)
{
	struct hid_device *hdev = input_get_drvdata(dev);
	struct pxn_v900 *drv = hid_get_drvdata(hdev);
	u16 strong, weak;

	if (!drv->ff_ready)
		return -ENODEV;

	strong = effect->u.rumble.strong_magnitude;
	weak = effect->u.rumble.weak_magnitude;

	drv->ff->report_id = PXN_V900_FF_REPORT_ID;
	drv->ff->cmd = 0x00;
	drv->ff->strong = strong >> 8;
	drv->ff->weak = weak >> 8;

	return hid_hw_output_report(hdev, (u8 *)drv->ff,
				    sizeof(*drv->ff)) < 0 ? -EIO : 0;
}

static int pxn_v900_init_ff(struct pxn_v900 *drv)
{
	struct hid_device *hdev = drv->hdev;
	struct input_dev *input = drv->input;
	int ret;

	if (!input)
		return -ENODEV;

	drv->ff = kzalloc(sizeof(*drv->ff), GFP_KERNEL);
	if (!drv->ff)
		return -ENOMEM;

	set_bit(FF_RUMBLE, input->ffbit);
	set_bit(FF_CONSTANT, input->ffbit);

	ret = input_ff_create_memless(input, NULL, pxn_v900_ff_play);
	if (ret) {
		kfree(drv->ff);
		drv->ff = NULL;
		hid_warn(hdev, "force feedback init failed: %d\n", ret);
		return ret;
	}

	drv->ff_ready = true;
	hid_info(hdev, "force feedback enabled\n");

	return 0;
}

static int pxn_v900_probe(struct hid_device *hdev,
			  const struct hid_device_id *id)
{
	struct usb_interface *intf;
	struct pxn_v900 *drv;
	int ret;

	if (!hid_is_usb(hdev))
		return -ENODEV;

	/*
	 * The wheel exposes more than one interface. Bind only to the first
	 * one to avoid the duplicate device registration seen in the logs.
	 */
	intf = to_usb_interface(hdev->dev.parent);
	if (intf->cur_altsetting->desc.bInterfaceNumber != 0)
		return -ENODEV;

	drv = devm_kzalloc(&hdev->dev, sizeof(*drv), GFP_KERNEL);
	if (!drv)
		return -ENOMEM;

	drv->hdev = hdev;
	hid_set_drvdata(hdev, drv);

	ret = hid_parse(hdev);
	if (ret) {
		hid_err(hdev, "parse failed: %d\n", ret);
		return ret;
	}

	ret = hid_hw_start(hdev, HID_CONNECT_DEFAULT & ~HID_CONNECT_FF);
	if (ret) {
		hid_err(hdev, "hw start failed: %d\n", ret);
		return ret;
	}

	ret = hid_hw_open(hdev);
	if (ret) {
		hid_err(hdev, "hw open failed: %d\n", ret);
		goto err_stop;
	}

	pxn_v900_init_ff(drv);

	hid_info(hdev, "PXN V900 wired wheel registered\n");

	return 0;

err_stop:
	hid_hw_stop(hdev);
	return ret;
}

static void pxn_v900_remove(struct hid_device *hdev)
{
	struct pxn_v900 *drv = hid_get_drvdata(hdev);

	hid_hw_close(hdev);
	hid_hw_stop(hdev);

	if (drv && drv->ff) {
		kfree(drv->ff);
		drv->ff = NULL;
	}
}

static const struct hid_device_id pxn_v900_devices[] = {
	{ HID_USB_DEVICE(USB_VENDOR_ID_PXN, USB_DEVICE_ID_PXN_V900) },
	{ }
};
MODULE_DEVICE_TABLE(hid, pxn_v900_devices);

static struct hid_driver pxn_v900_driver = {
	.name			= "hid-pxn-v900",
	.id_table		= pxn_v900_devices,
	.probe			= pxn_v900_probe,
	.remove			= pxn_v900_remove,
	.report_fixup		= pxn_v900_report_fixup,
	.input_mapping		= pxn_v900_input_mapping,
	.input_configured	= pxn_v900_input_configured,
};
module_hid_driver(pxn_v900_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("xRookieFight");
MODULE_DESCRIPTION("HID driver for PXN V900 wired racing wheel");
