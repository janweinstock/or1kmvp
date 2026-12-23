# OpenRISC 1000 Multicore Virtual Platform (or1kmvp)

This repository contains the source code of `or1kmvp`, an OpenRISC 1000
Multicore Virtual Platform based on SystemC/TLM. It models a regular
symmetric multiprocessor design with a configurable number of processors and
a set of I/O peripherals. `or1kmvp` is detailed enough to run the Linux
kernel and fast enough to allow interactive command-line use.
Depending on the host computer, this full system simulator reaches a total
performance of around 35 MIPS (which are split among all instruction set
simulators present in the system).
It is intended to be used by software developers to test and run parallel
OpenRISC applications without the need for physical OpenRISC hardware.
Furthermore, it can also be used as a starting point for custom SystemC
and OpenRISC based Virtual Platforms.

[![Build Status](https://github.com/janweinstock/or1kmvp/actions/workflows/cmake.yml/badge.svg?branch=main)](https://github.com/janweinstock/or1kmvp/actions/workflows/cmake.yml)
[![Sanitizer Status](https://github.com/janweinstock/or1kmvp/actions/workflows/asan.yml/badge.svg?branch=main)](https://github.com/janweinstock/or1kmvp/actions/workflows/asan.yml)
[![Linter Status](https://github.com/janweinstock/or1kmvp/actions/workflows/lint.yml/badge.svg?branch=main)](https://github.com/janweinstock/or1kmvp/actions/workflows/lint.yml)
[![Nightly Status](https://github.com/janweinstock/or1kmvp/actions/workflows/nightly.yml/badge.svg?branch=main)](https://github.com/janweinstock/or1kmvp/actions/workflows/nightly.yml)
[![Code Style](https://github.com/janweinstock/or1kmvp/actions/workflows/style.yml/badge.svg?branch=main)](https://github.com/janweinstock/or1kmvp/actions/workflows/style.yml)

----
## Build & Installation

`or1kmvp` needs a C++17 compiler, `cmake` (3.16 or newer), `ninja`, `git` and
`libelf`. Its other dependencies are fetched and built automatically during
configuration:
* `SystemC`: the underlying simulation engine
* [`vcml`](https://github.com/machineware-gmbh/vcml): a SystemC addon library
  with TLM models for peripherals etc.
* [`mwr`](https://github.com/machineware-gmbh/mwr): utility library used by
  `vcml`
* [`or1kiss`](https://github.com/janweinstock/or1kiss): the OpenRISC 1000
  instruction set simulator

To use your own copy of a dependency instead, point the environment variables
`SYSTEMC_HOME`, `VCML_HOME`, `MWR_HOME` or `OR1KISS_HOME` to its sources before
configuring.

1. Install the required packages. Everything but the first line is optional
   and enables graphics (SDL, VNC), user-mode networking (slirp), scripting
   (Lua), USB passthrough and the Linux boot tests (pexpect):
    ```
    sudo apt-get install cmake ninja-build git libelf-dev \
        libsdl2-dev libvncserver-dev libslirp-dev liblua5.3-dev \
        libusb-1.0-0-dev python3-pexpect
    ```

2. Clone the repository including its submodules:
    ```
    git clone --recursive https://github.com/janweinstock/or1kmvp.git
    cd or1kmvp
    ```

3. Configure, build, test and install using one of the presets:
    ```
    cmake --workflow --preset gcc-release
    ```
   This builds in `BUILD/gcc-release/.BUILD`, boots Linux on platforms with
   one, two and four processors as a test and installs to `BUILD/gcc-release`.
   Run `cmake --list-presets` to see the other presets (debug builds, `clang`,
   sanitizers and `clang-tidy`).

   Without presets, the usual procedure works as well:
    ```
    cmake -B <build-dir> -G Ninja -DCMAKE_BUILD_TYPE=Release \
          -DCMAKE_INSTALL_PREFIX=<install-dir> -DOR1KMVP_BUILD_TESTS=ON
    cmake --build <build-dir> --target install
    ctest --test-dir <build-dir> --output-on-failure
    ```

4. After installing, the following files and directories should be present:
    ```
    <install-dir>/bin/or1kmvp # simulator binary
    <install-dir>/config/     # example configuration files
    <install-dir>/sw/         # Linux kernel, device trees and SD card image
    <install-dir>/vplaunch/   # launch manifests for vplaunch
    ```

Source code is formatted with `clang-format`; run `./utils/format.py -i`
before committing.

----
## Operation
To start simulation, you can run
```
<install-dir>/bin/or1kmvp -f <install-dir>/config/[up.cfg|smp2.cfg|smp4.cfg]
```
The `up.cfg` constructs a uniprocessor system, while `smp2.cfg` and `smp4.cfg`
yield systems with two and four processors. All of them boot Linux 5.4 from
`<install-dir>/sw`. Individual settings can be overridden on the command line
using `-c <property>=<value>`.

Each configuration opens a number of TCP ports. `up.cfg` uses the ones below,
`smp2.cfg` and `smp4.cfg` use `56xxx` and `57xxx` instead:

| Port            | Purpose                                     |
|-----------------|---------------------------------------------|
| `55010`         | UART 0 (also attached to the terminal)      |
| `55011`         | UART 1                                      |
| `55100 + cpu`   | GDB remote serial protocol, one per CPU     |
| `55200`         | VNC (framebuffer and keyboard)              |

### vplaunch

The platform ships `vplaunch` manifests for all three configurations. They start the simulation locally or
on a remote host and forward its UART, GDB and VSP session ports:
```
export VPLAUNCH_MANIFEST_DIR=<install-dir>/vplaunch
vplaunch list
vplaunch launch up --session               # waits for a debugger to attach
vplaunch launch smp2 -- -c system.session=-1         # just run
vplaunch -C user@host: launch --upload <install-dir>/vplaunch/smp4.vplaunch
```
The manifests request a VSP session, so the simulation halts at startup until
a client (e.g. ViPER) connects, unless you pass `-c system.session=-1`.
They do not configure a display: a VSP client such as ViPER attaches its own
VNC backend to `system.console` to show the framebuffer. To get a VNC server
without one, add `-c system.console.backends=vnc:<port>`.

----
## Networking
The simulator can run with networking support, if a tap device has been created
before starting the simulation. Assuming one of the default platform config
files is being used, you can run the following commands to enable networking:
```
sudo <install-dir>/bin/or1kmvp-tapnet start tap0
<install-dir>/bin/or1kmvp -f up.cfg
... use the simulator ...
sudo <install-dir>/bin/or1kmvp-tapnet stop tap0
```

From within the simulator, you can use `arping`, `ping`, `wget` etc. to test
the network connection. In its default configuration, the host PC has the IP
address `10.0.0.1` and the VP uses `10.0.0.2`. The `or1kmvp-tapnet` utility
also sets up NAT, allowing the simulator to connect to the internet using the
host as a gateway.

From the host you can connect to a running simulator using `telnet` or `ssh`:
```
telnet 10.0.0.2
ssh root@10.0.0.2
```

----
## Debugging
It is possible to connect GDB to a running simulation and investigate what each
processor is doing. The debug context is bare-metal, meaning you will need
a bare-metal debugger, i.e., `or1k-elf-gdb` or `gdb-multiarch`. To connect to a
VP running Linux, you can try the following (use port `55100 + coreid` when
running SMP):
```
or1k-elf-gdb <install-dir>/sw/vmlinux-5.4.elf
(gdb) target remote :55100
(gdb) break do_one_initcall
(gdb) continue
(gdb) backtrace
(gdb) watch jiffies_64
(gdb) detach # disconnect
(gdb) target remote :55101
(gdb) ... do stuff on core 1...
(gdb) kill   # terminate simulation
```

By default, the processor will not wait for GDB and instead immediately start
executing code. To change that, you can use the `-c system.cpu0.gdb_wait=true`
command line switch to tell CPU0 to wait for GDB.

The processors also implement the debugging interface of `vcml`, which is used
by VSP sessions (`-c system.session=<port>`) and tools built on top of them:
* breakpoints, watchpoints and single stepping
* access to general purpose and special purpose registers
* virtual and physical memory access, including address translation
* symbols, loaded from the ELF files listed in `system.cpu<n>.symbols`
* disassembly, with jump and branch destinations resolved to symbols, e.g.
  `l.jal   0xc0004000 <initcall_blacklisted>`
* stack traces that work without debug information or frame pointers by
  analysing function prologues, e.g. at a breakpoint in `do_one_initcall`:
  ```
  do_one_initcall <- kernel_init_freeable <- kernel_init <- ret_from_fork
  ```

To debug software that is running within Linux, you can simply use the
`gdbserver` utility with an active network connection between host and
simulator (see Networking):

```
on the VP:
# gdbserver :54321 ./myprogram

on the host using or1k-linux-gdb:
(gdb) target remote 10.0.0.2:54321
(gdb) ... do stuff ...
(gdb) kill
```

----
## Memory Map
This is the memory map of the system. Kernel device trees must be kept in sync
with this.

```
0: 0x00000000 .. 0x07ffffff -> memory
1: 0x90000000 .. 0x90001fff -> uart8250
2: 0x92000000 .. 0x92001fff -> ethoc
3: 0x98000000 .. 0x98001fff -> ompic
```
Note that the default configuration for this system comes with 128MB of memory.
You can increase this using the `system.mem.size` property (either via a
config file or via the `-c` command line switch). If you change memory size,
the default memory map will automatically adjust.

----
## System Image
The Linux system uses `dev/mmcblk0p1` as its root filesystem. You can either
modify it directly from within the simulation (make sure `sw/sdcard0.gpt` is
writable) or on your host PC. For the latter, do the following:
```
sudo losetup -f -P <install-dir>/sw/sdcard0.img # setup /dev/loopXX
losetup -a | grep sdcard0.gpt # figure out which loop device was used
# figure out which loop device was used, it should have two partitions p1/p2
sudo mount /dev/loopXXp1 /mnt
# make your changes in /mnt
sudo umount /mnt
sudo losetup -d /dev/loopXX # detach loop device
```

----
## License

This project is licensed under the Apache-2.0 license - see the
[LICENSE](LICENSE) file for details.
