# Naqqall - USB Image Writer

Naqqall is a lightweight, GTK-based desktop application for writing
operating system images to USB storage devices.

![Naqqall Screenshot](images/Naqqall_Screenshot.png)

Originally designed with FreeBSD as its primary target, Naqqall
provides a simple graphical interface for selecting disk images,
choosing destination devices, checking device capacity, and writing
images to removable storage media.

The application is also intended to support Linux and other
compatible Unix-like operating systems.

Naqqall includes a simulation mode that allows users to test the
image-writing workflow without modifying the destination device.

## Features

- Simple and intuitive GTK graphical interface.
- FreeBSD as the primary target platform.
- Cross-platform design for FreeBSD and Linux.
- Select disk images using a graphical file browser.
- Support for common image formats:
  - .img
  - .iso
  - .raw
  - .xz
- Detect available storage devices.
- Refresh the list of available devices.
- Check image size before writing.
- Check destination device capacity.
- Prevent writing images that exceed device capacity.
- Display a confirmation dialog before writing.
- Simulation mode for testing without modifying storage devices.
- Privileged image writing support.

## Supported Platforms

Primary target:
- FreeBSD

Additional target:
- Linux

Other BSD systems may be supported in the future, depending on
device discovery, privilege management, and system compatibility.

## Requirements

- FreeBSD or Linux.
- GTK 3 development libraries.
- GCC or Clang.
- pkg-config.
- Appropriate system utilities for disk image writing.
- Administrative privileges for accessing raw storage devices.

## Dependencies

### FreeBSD

Install the required packages using pkg:

    pkg install gtk3
    pkg install pkgconf
    pkg install gcc

Alternatively, use the Clang compiler included with FreeBSD.

### Linux (Debian, Ubuntu and derivatives)

    sudo apt install build-essential
    sudo apt install libgtk-3-dev
    sudo apt install pkg-config
    sudo apt install util-linux
    sudo apt install policykit-1

## Building

Compile the application using GTK 3 and pkg-config:

    cc -Wall -Wextra -o naqall main.c \
        $(pkg-config --cflags --libs gtk+-3.0)

On FreeBSD, ensure that the GTK 3 and pkg-config paths are
available to the compiler.

Replace main.c with your actual source filename if necessary.

## Running

Launch the application:

    ./naqall

Administrative privileges may be required when performing
actual image writing.

Privilege escalation and disk-writing commands may differ
between FreeBSD and Linux.

## Usage

1. Launch Naqqall.
2. Click "Browse" to select an operating system image.
3. Select the destination USB device.
4. Click "Refresh" to update the device list if necessary.
5. Leave "Simulate Only" enabled to test safely.
6. Click "Flash Image".
7. Review the confirmation dialog.
8. Confirm the operation to proceed.

To perform actual image writing, uncheck "Simulate Only"
before clicking "Flash Image".

## Simulation Mode

Naqqall includes a "Simulate Only" checkbox.

When enabled:
- Preliminary image validation is performed.
- Destination capacity is checked.
- The confirmation dialog is displayed.
- The image-writing operation is simulated.
- No data is written to the destination device.

When disabled:
- The application proceeds with actual image writing.
- The user must confirm the destructive operation.
- Administrative privileges are used where required.

Simulation mode is enabled by default for safety.

## Safety Warning

WARNING: Writing an image to a storage device will destroy
existing data on that device.

Always verify the selected destination before proceeding.

Selecting the wrong device can result in permanent data loss.

Pay particular attention to device naming conventions:

FreeBSD:
    /dev/da0
    /dev/da1

Linux:
    /dev/sdb
    /dev/sdc

Device names vary depending on the hardware and operating
system configuration.

Never assume that a particular device name will always
refer to the same physical device.

Simulation mode is recommended when testing the application.

## Project Status

Naqqall is currently under development.

The project aims to provide a straightforward, reliable
graphical USB image writer with FreeBSD as its primary
development and deployment platform.

Linux compatibility is also a development goal.

The graphical interface, image validation, destination
capacity checks, and simulation functionality are part
of the current development effort.

Platform-specific device discovery and privileged image
writing are being developed and tested.

## License

Specify your preferred open-source license here.

For example:

MIT License

See the LICENSE file for details.

## Author

Naqqall Development Team

------------------------------------------------------------

Naqqall - A simple USB image writer, built with FreeBSD in mind.
