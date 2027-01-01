# <img src="images/naqqall_icon_transparent_glow.png" alt="Naqqall" width="75"> Naqqall - USB Image Writer 

Naqqall is a lightweight, GTK-based desktop application designed primarily for FreeBSD and GhostBSD users to write operating system images to USB storage devices.
<p style="color: red;"><strong>⚠️ WARNING:</strong> As of December 31st, 2026, Naqqall is testing working for FreeBSD 15, but you should still treat it as an early beta. Recently added functionality has yet to be tested on Liunx - please stay tuned for updates.</p>

![Naqqall Screenshot](images/Naqqall_Screenshot.png)

Naqqall provides a simple graphical interface for selecting disk images,
choosing destination devices, checking device capacity, and writing
images to removable storage media. The application is also intended to support Linux and other
compatible Unix-like operating systems that run compatible versions of GTK
and have the necessary backend utilities such as "dd". Naqqall also includes a *simulation* mode that allows users to test the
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
- Display selected image and destination information.
- Separate device discovery and image-writing operations to
  accommodate platform differences.
- Use system disk-writing utilities rather than implementing
  low-level disk access directly.
- Provide safeguards against accidentally selecting an
  undersized destination device.

## Supported Platforms

Primary target:
- FreeBSD / GhostBSD

Additional target:
- Linux

Other BSD systems may be supported in the future, depending on
device discovery, privilege management, and system compatibility.

Platform-specific functionality may differ between operating
systems. In particular, storage device discovery, device naming,
and privilege escalation are handled differently by FreeBSD
and Linux.

## Requirements

- FreeBSD or Linux.
- GTK 3 development libraries.
- GCC or Clang.
- pkg-config.
- Appropriate system utilities for disk image writing.
- Administrative privileges for accessing raw storage devices.

A working graphical desktop environment is also required to run
the GTK application.

## Dependencies

### FreeBSD

Install the required packages using pkg:

    pkg install gtk3
    pkg install pkgconf
    pkg install gcc

Alternatively, use the Clang compiler included with FreeBSD.

Depending on the implementation, additional system headers or
development packages may be required for storage device discovery.

### Linux (Debian, Ubuntu and derivatives)

    sudo apt install build-essential
    sudo apt install libgtk-3-dev
    sudo apt install pkg-config
    sudo apt install util-linux
    sudo apt install policykit-1

The required privilege-management package may vary depending on
the Linux distribution and desktop environment.

## Building

Naqqall includes a Makefile to simplify compilation and
installation.

The Makefile uses pkg-config to locate the GTK 3 development
headers and libraries automatically.

To compile the application, run:

    make

This builds the executable:

    ./naqqall

The Makefile uses the following build configuration:

- Compiler: cc
- Source file: src/main.c
- Target executable: naqqall
- GTK version: GTK 3
- Compiler warnings: -Wall -Wextra
- Optimization: -O2

### Build Requirements

Ensure the following tools and development libraries are
installed before building:

- GCC or Clang.
- GNU Make.
- pkg-config.
- GTK 3 development libraries.

### Cleaning the Build

To remove the compiled executable:

    make clean

### Installing

To install Naqqall into /usr/local/bin:

    sudo make install

The Makefile supports DESTDIR for staged installations.
For example:

    make install DESTDIR=/tmp/naqqall-stage

The resulting executable will be installed under:

    /tmp/naqqall-stage/usr/local/bin/naqqall

### Available Make Targets

- make        - Compile Naqqall.
- make clean  - Remove the compiled executable.
- make install - Install the executable into /usr/local/bin.

The Makefile uses the system C compiler and GTK 3 libraries,
allowing the same basic build process to be used on FreeBSD
and Linux.

## Running

Launch the application:

    ./naqall

Administrative privileges may be required when performing
actual image writing.

Privilege escalation and disk-writing commands may differ
between FreeBSD and Linux.

The application should normally be launched from the desktop
user's session. Privileges should be requested only when
required for the actual disk-writing operation.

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

Before proceeding, verify that the selected destination is
the intended removable storage device.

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

Simulation mode is intended to test the application's workflow
and validation logic. It does not guarantee that a real write
operation will succeed, since actual device access, permissions,
hardware condition, and operating-system behavior are not tested
by a simulated operation.

## Image Formats

Naqqall is designed to accept common disk image formats:

- .img - General-purpose disk images.
- .iso - Optical disc and operating system installation images.
- .raw - Raw disk image files.
- .xz - XZ-compressed image files.

File selection support does not necessarily mean that every
format is automatically decompressed or transformed before
writing.

In particular, compressed .xz images require decompression
support before they can be written as their original disk image
contents. This functionality should be verified in the current
implementation.

## Device Discovery

Naqqall is intended to identify available storage devices and
present them in a selectable list.

The device list can be refreshed to detect devices connected
after the application has started.

Device discovery is platform-dependent:

FreeBSD commonly identifies USB storage devices using device
names such as:

    /dev/da0
    /dev/da1

Linux commonly identifies USB storage devices using names such as:

    /dev/sdb
    /dev/sdc

These examples are not guaranteed device names. Actual names
depend on the hardware, storage controller, kernel, and
operating-system configuration.

Device discovery should distinguish physical storage devices
from their individual partitions wherever possible.

## Image Validation and Capacity Checks

Before writing an image, Naqqall checks the selected image
and destination device.

The intended validation process includes:

- Confirming that an image file has been selected.
- Checking that the selected image can be accessed.
- Determining the image size.
- Confirming that a destination device has been selected.
- Determining the available destination capacity.
- Preventing an image from being written when it exceeds the
  destination capacity.

Capacity checks are important because writing an image to a
device that is too small will result in an incomplete or
unusable installation medium.

The destination device should always be checked before the
write operation begins.

## Image Writing

Actual image writing is a destructive operation.

The selected image is written directly to the destination
storage device using an appropriate system utility.

Depending on the operating system, the required command,
privilege mechanism, and device access method may differ.

The application should ensure that:
- The destination device is correctly identified.
- The user has confirmed the operation.
- The required permissions are available.
- The write operation is executed against the selected device.
- The result of the writing operation is checked.

A successful write should ideally be followed by appropriate
completion reporting and, where supported, device
synchronization to ensure pending writes have been flushed.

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

Never assume that a particular device name will always refer
to the same physical device.

Simulation mode is recommended when testing the application.

Do not disconnect the destination device while an image is
being written.

Do not shut down the computer or interrupt the writing process
until the operation has completed.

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

Some functionality may be incomplete or behave differently
depending on the operating system. In particular, compressed
image handling, device discovery, privilege escalation, and
write-progress reporting may require further development.

## License

MIT License

See the LICENSE file for details.

------------------------------------------------------------

Enjoy Naqqall!
