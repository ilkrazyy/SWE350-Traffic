# DE10 Traffic Signal Simulator

SWE-350 Embedded Systems I · Milestone 5 · Release 4

The ARM HPS reads switches and pushbuttons, advances the traffic controller and drives the LED and seven-segment outputs. A pedestrian request is served after an all-red interval. The controller also supports emergency override, reset and accelerated timing.

## Milestone 5 submission

**[Watch the Milestone 5 screencast on Google Drive](https://drive.google.com/file/d/14SdUsaZzLFqRKIlnHV8k15WbRuswuMkx/view?usp=sharing)** (12:13)

The presentation covers the project, implemented features, embedded design and source code. The [DE10 demonstration](https://drive.google.com/file/d/14SdUsaZzLFqRKIlnHV8k15WbRuswuMkx/view?usp=sharing&t=649) begins at 10:49.

The final submission uses the same controller and FPGA interface as Milestone 4. The source headers and program banner retain the Release 3 name. Extract `Milestone5Code.zip` and open `de10_traffic_release3/` to run the commands below. Halo includes the final design report, test plan and README separately.

## Build and test on Linux

With GCC, GNU Make and Python 3.8 or later, run the following from the repository root.

```sh
make clean
make verify
./traffic_sim --simulate --log host.csv
```

Try `demo on`, then `run`. When GREEN appears, enter `request` and watch the crossing. Enter `quit` to stop.

## Run on the DE10-Standard

Follow the [board setup and recording instructions](README.txt) before accessing registers. Check the active firmware using `sh check_board.sh` after building both executables.

| Loaded firmware | Build | Executable |
| --- | --- | --- |
| DE10_Standard_Computer.rbf (external) | make all | traffic_sim |
| swe350_mm.rbf (included) | make legacy | traffic_swe350 |

## Repository materials

- Milestone 4 archive — [technical design](docs/Technical_Design_Specification.docx) and [test plan](docs/Test_Plan.docx)
- [Source](src), [headers](include), [optional driver](driver) and [FPGA files](fpga)
- [Automated tests](tests) and [host validation output](evidence/host_validation.txt)
- [Screencast guide](SCREENCAST.txt)

The [original muted hardware clip](evidence/Milestone4Demo.mp4) is retained for the timestamps in the original test plan. The [paired screenshots](evidence/frames) show the LCD, HEX countdown and terminal. The test plan reports measured hardware intervals separately from host tests.

## Optional DE10-Standard LCD

Add `--lcd` to the working hardware command to display the traffic phase and a pedestrian instruction on the separate 128 × 64 LCD. The two rightmost HEX digits keep counting down. See [setup and SPI ownership](README.txt) before use. Run `./traffic_sim --simulate --lcd` for a text preview.

![Software-rendered LCD frames](docs/DE10LCD.png)
