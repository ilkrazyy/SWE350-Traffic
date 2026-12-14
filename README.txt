DE10 Traffic Signal Simulator | Kainoa Yee | SWE-350
Milestone 4 • Embedded Application Release 3 • December 13, 2026

Git repository URL: https://github.com/ilkrazyy/SWE350-Traffic
Hardware screencast (muted)
https://github.com/ilkrazyy/SWE350-Traffic/blob/main/evidence/Milestone4Demo.mp4
Open the video on GitHub or select Download raw file. The video and
screenshots are online in the evidence folder, outside the ZIP.

SubmissionMilestone4.zip contains Milestone4Evidence/de10_traffic_release3/.
That folder corresponds to the GitHub repository root. The two reports
are also included under docs/ and supplied separately in Halo.

1. Build and identify the current board configuration
Extract the ZIP and copy the whole de10_traffic_release3 directory to the
board using FileZilla. Keep your old release in a separate folder. In SSH:

  cd de10_traffic_release3
  make clean
  make all legacy
  make test
  sh check_board.sh

The last command is read-only. Verify operating, the active firmware, the
lightweight bridge and the displayed addresses against your board setup.
If the firmware property is absent, verify the actual boot image with the
course boot configuration before running. A file on disk is insufficient.

Choose ONE line for your current shell based on the active image:
  APP=./traffic_sim       # DE10_Standard_Computer.rbf (pushbutton example)
  APP=./traffic_swe350    # swe350_mm.rbf (previous class setup)

2. Standard FPGA update, only if needed
The example supplies address_map_arm.h and interrupt_ID.h but no DTBO or
RBF. The new fpga/DE10_Standard_Computer.dtbo uses the course FPGA region
and the example's addresses. The RBF implements the hardware. Do not rename
swe350_mm.rbf or use it with the new overlay. The old matched pair is in fpga/.
If the standard image already runs, skip programming. Otherwise confirm
that your course board image supplies the correct DE10_Standard_Computer.rbf.
If absent, obtain it from your course DE10-Standard Computer distribution
or keep using the separate swe350 build. Stop the old app and unload any
KEY driver before changing FPGA images. Never stack the two overlays.

On the course Linux configfs setup, use a clean boot with the prior course
overlay disabled through its boot configuration. Use the following as root
ONLY with an empty overlays directory and no active FPGA-region firmware.
Leave a working boot configuration intact if you are unsure how it loads.
From the project directory run:

  sh load_standard.sh
  sh check_board.sh

The script loads only for this session. It does not change boot settings.
If the old overlay auto-loads on reboot, select the matching executable again.
To rebuild the supplied DTBO with the course device tree compiler use
make overlay. To compare the compiled DTBO, source, example header and app
on a Python 3.8+ development machine, run make check-map after make all.

3. Record inputs and the functional demonstration
Use a root board terminal. Turn SW0, SW1 and SW2 off. Use the APP line from
step 1. Choose a new filename for each recording if logs already exist.

  "$APP" --hardware --map-confirmed --io-check --log io_check.csv

Toggle SW0, SW1 and SW2 individually, returning each to off. Press and
release KEY0 and KEY1 separately. Expect idle dashes and normalized values
0, 1, 0, 2, 0. Ctrl+C ends this check. Run cat io_check.csv.
If KEY bits drop when pressed add --keys-active-low. Standard HEX defaults
high and course HEX defaults low. Verify dashes and digits. Use --hex-active-low
or --hex-active-high if needed. Repeat verified flags on both runs.

  "$APP" --hardware --map-confirmed --log release3_board.csv

Follow SCREENCAST.txt. Ctrl+C exits. Then run:
  tail -n 35 release3_board.csv

4. Development and optional driver
Host: make clean && make verify
Interactive: ./traffic_sim --simulate --log host.csv
Try demo on, run, request, emergency on, emergency off, reset, stop, quit
one per line. Wait for GREEN before request and for WALK before emergency.
Eclipse CDT: File > New > Makefile Project with Existing Code. Select the
project root and your ARM Linux GCC toolchain. Set make target all or legacy.
For a cross build set CC=arm-linux-gnueabihf-gcc if installed. Clean before
changing compilers. Run ARM builds on the board and host tests on native GCC.

The optional key snapshot driver is for the standard map by default.
Build with make driver KDIR=/path/to/matching/kernel/build for the exact
target kernel and architecture. For the legacy module clean the driver build
first, then add KCFLAGS=-DSWE350_LEGACY to make driver. Verify the module
profile matches the running firmware. On the board:
  insmod driver/de10_traffic_keys.ko map_confirmed=1
  ls -l /dev/de10_traffic_keys
  "$APP" --hardware --map-confirmed --key-driver --io-check --log driver.csv
  # After Ctrl+C
  rmmod de10_traffic_keys

Direct I/O needs no kernel build. The application polls keys. It uses the
example's address map without installing its unfinished interrupt handler.
Do not run the example alongside the traffic application.

5. Git history
  git clone https://github.com/ilkrazyy/SWE350-Traffic.git restored_release3
  git -C restored_release3 log --oneline -5

6. Review guide
  src/ and include/     HPS application and shared declarations
  driver/               Optional kernel module and Kbuild rules
  fpga/                 Original swe350_mm RBF, DTS and DTBO, plus the new
                        standard DTS and DTBO. Standard RBF is external.
  fpga/reference/       Supplied address and interrupt headers
  docs/                 Technical design, test plan and Word README
  tests/                C tests, Python CLI suite and overlay checker
  evidence/             GitHub only. Hardware video, screenshots and host logs

Use make verify on a native host with GCC, GNU Make and Python 3.8+.
The two executable tests take about 20 seconds. The expected negative test
prints "CSV logging disabled" for a missing directory. Check the summaries.
The optional make sanitize requires sanitizer support in the host compiler.


7. Optional LCD on the FPGA Academy DE10-Standard
Use the physical LCD only if SPI0 and the LCD pins are available for this
program. Stop other LCD demos first. No firmware changes are required.
Use the APP selected in section 1 in the same shell.
  make clean && make all legacy test
  "$APP" --hardware --map-confirmed --lcd --log lcd_board.csv

For a terminal-only preview use ./traffic_sim --simulate --lcd instead.
The standard FPGA HEX1 and HEX0 countdown stays active. LCD messages change
on phase changes and KEY0 requests. WAIT means a request is queued. Only
WALK / CROSS NOW permits a new crossing in this classroom simulation.
RED / FINISH ONLY is the clearance interval. See SCREENCAST.txt.

If the LCD reports busy, do not unload active kernel drivers. Omit --lcd
to run the original demonstration. Check for an SPI driver with:
  ls -l /sys/bus/platform/devices/*fff00000*/driver
  ls /dev/spidev* /dev/*lcd*
The preview and unit tests exercise the renderer without accessing a panel.
