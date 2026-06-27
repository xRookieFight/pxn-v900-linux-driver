# hid-pxn-v900

Linux kernel HID driver for the **PXN V900 wired racing wheel**
(USB `2f24:010d`).

By default the wheel binds to `hid-generic`, which exposes the axes with the
wrong mapping. This driver claims the device, maps the steering wheel and pedals
to stable `ABS_*` axes, and lays the groundwork for force feedback.

## What it does

- Binds only to USB ID `2f24:010d`, interface 0 (prevents the duplicate device
  registration seen with the generic driver).
- Maps inputs:
  - Steering wheel → `ABS_X`
  - Brake pedal → `ABS_Z`
  - Accelerator pedal → `ABS_RZ`
  - Buttons → `BTN_*`
- Sets ABS calibration (range, fuzz, flat/deadzone) for stable normalization.
- Falls back to a built-in joystick report descriptor if the device reports a
  missing or malformed one.
- Registers force feedback hooks (`FF_RUMBLE`, `FF_CONSTANT`) and writes effects
  to OUT endpoint `0x02`. The transport is wired up; tune the effect payload to
  the hardware once captured.

## Build

Requires kernel headers for the running kernel (`kernel-devel` /
`linux-headers-$(uname -r)`) and a C compiler.

```bash
make            # builds the module and the test tool
make module     # kernel module only
make tool       # userspace test tool only
```

## Install

### DKMS (preferred — survives kernel updates)

```bash
sudo ./install.sh
```

Uses DKMS when available, otherwise falls back to `make install`.

### Manual

```bash
sudo make install
```

### Uninstall

```bash
sudo ./uninstall.sh
```

## Load / unload

```bash
sudo modprobe hid-pxn-v900     # load
sudo modprobe -r hid-pxn-v900  # unload
```

For a locally built (not installed) module:

```bash
sudo insmod src/hid-pxn-v900.ko
sudo rmmod hid-pxn-v900
```

Confirm it bound:

```bash
dmesg | grep pxn-v900
```

## Test

### evtest

```bash
sudo evtest
```

Select the PXN wheel and move the wheel/pedals to watch `ABS_X`, `ABS_Z`,
`ABS_RZ` events.

### Bundled tool

```bash
make tool
./tools/test-input            # auto-detects the wheel
./tools/test-input /dev/input/event20
```

Prints live `steering`, `throttle`, `brake` values.

## Troubleshooting

**Device still uses hid-generic.** Unbind it and reload:

```bash
sudo modprobe -r hid-pxn-v900
sudo modprobe hid-pxn-v900
```

If another driver grabbed it, unbind via sysfs:

```bash
echo -n "<hid-id>" | sudo tee /sys/bus/hid/drivers/hid-generic/unbind
```

Find `<hid-id>` under `/sys/bus/hid/devices/`.

**Permission denied on /dev/input/event\*.** Read access needs root or the
`input` group:

```bash
sudo usermod -aG input "$USER"   # log out / back in
```

**Module won't build.** Install kernel headers matching `uname -r`:

```bash
# Fedora
sudo dnf install kernel-devel-$(uname -r)
# Debian/Ubuntu
sudo apt install linux-headers-$(uname -r)
```

**Wheel not detected after reconnect.** The driver handles re-probe cleanly;
if the node does not reappear, check `dmesg` for probe errors and replug.

**Wrong axis mapping.** Capture the raw report with `usbhid-dump` and adjust the
`pxn_v900_input_mapping` table in `src/hid-pxn-v900.c`.

## License

GPL-2.0. See [LICENSE](LICENSE).
