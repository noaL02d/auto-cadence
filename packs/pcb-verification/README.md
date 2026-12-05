# PCB verification pack

Run Cadence post-layout checks and circuit simulations from a single board case
or an ordered batch. Each check records the verdict, available measurements and
original results. A real run uses the Cadence GUI on a private project copy.

Use this pack with the version of auto-cadence that supports workspace packs and
desktop recipes. Copy the complete `pcb-verification` directory into `<workspace>/packs/`.
`ac init` also copies the bundled pack when it initializes a workspace from
this distribution. The pack is discovered at startup. It defines its own app
profiles, so the built-in Allegro and Router entries keep their current commands.

## Run a case or a batch

```powershell
ac capability lint
ac verify drc packs/pcb-verification/examples/board-a.acverify --mock
ac run suite pcb-verification packs/pcb-verification/examples/jobs.json --mock
ac verify impedance D:\boards\alpha.acverify --mock --json
ac run suite pcb-verification D:\boards\jobs.json
```

The supplied cases in `examples/` contain placeholder paths for real CAD
projects. They run as-is in mock mode. Each real case uses `"schemaVersion": "1.0"`,
a board ID and an ordered list of enabled checks. The suite runs enabled
checks in the order defined in `suite.json`. The jobs manifest lists paths
relative to itself. Relative paths in a case are resolved against that case.

- `drc`, `connectivity`, `dfm` and the Aurora checks take a `board` path.
  Configure DesignTrue rules in Allegro before running DFM. Set
  `settings.dfm.ruleName` to the configured rule displayed by Constraint
  Manager. Set `settings.dfm.ruleDomain` to `DFA` for assembly or `DFT` for
  test. The default `DFF` selects fabrication. Assign the constraints in the
  project and enable the corresponding checks in Analysis Modes. The DFM run
  requires evidence the rule is present, online DFM is enabled, and the check
  ran. Review the raw domain rows in the report.
- `netlist` pairs the board with `captureProject`, a Capture `.opj` file that
  has already been set up for PCB Design Sync. Set `settings.netlist.layoutPath`
  to the linked board's path relative to `projectRoot` if it differs from
  `allegro/<board-filename>`. The recipe verifies the staged board path in the
  comparison and dismisses the preview.
- `impedance`, `crosstalk`, `return-path` and `ir-drop` use the native settings
  file saved from the corresponding workflow on this board. Specify its path as
  `settings.<check>.setup`. Prepare the net selection, stackup, models, and
  the required VRM/sink loads in Cadence.
- `pspice` uses a Capture `.opj` with an existing profile, models, and stimulus
  configuration. Set `settings.pspice.profile` to the simulation profile name and
  `solverLog` and `waveform` to the profile-generated `.out` and `.dat` paths,
  relative to the project root. The runner copies the project and sets aside
  previous outputs in the copy.
  Configure outputs in Profile Data Collection before running the batch. Add
  named scalar measurements to the PSpice setup when you need pass/fail limits.
  Use lowercase names for solver measurements. The solver's reported total
  power dissipation is also available as `totalPowerW` when present.

The workflow can call the same capability and assert its verdict.

```text
workflow verify-board(version: 2) {
  params {
    input: file[.acverify] required
  }
  [drc] call cadence.verify.drc(input: input) as drc
  assert drc.verdict == "pass", "DRC acceptance failed"
}
```

Register the workflow with `ac workflow create verify-board` and
`ac workflow apply verify-board verify-board.cflow`. Run it with
`ac run start verify-board --input D:\boards\alpha.acverify`.

## Results and real desktop runs

Each analysis records a result JSON with a verdict and an artifact list. A batch
also writes `suite-result.json` with verdict counts and each case's results.
The run directory contains `plan.json`, `events.jsonl`, `ui-trace.jsonl`, and
`run.json` alongside the check outputs. Each invocation has a separate directory.
Checks exceeding a limit produce `fail`. Missing required inputs, missing configured
metrics, and failed GUI or solver operations produce `error`. The batch continues
and exits nonzero when any such result exists. A successful analysis with no
limits is `not_evaluated`. The CSV mappings declare the expected units. For example,
`maxDropMv` is in mV and `maxCrosstalkPercent` is a percentage.

Set `CADENCE_ROOT` to SPB 25.1 and build `ac-agent.exe` beside `ac.exe`. Run
in a logged-in, unlocked Windows session with the required enterprise and
solver products available. The GUI runner uses foreground input, so keep that
desktop free while a batch runs. It restricts GUI actions to windows in the
run's Windows job and saves window, UIA and screenshot evidence on failures.
The `work` directory below a check holds the private design/project copy.
Capture cases reserve a fresh PSpice Simulation Manager. A manager already
running in the desktop session produces a diagnostic so the runner can leave
that instance available to its original caller.
For longer solver jobs, adjust the recipe's solver wait `timeoutMs` and the
workspace's `defaultTimeoutMs`.

For site-specific menus or result formats, update the relevant declarative
recipe or locator in the pack, then run `ac capability lint` and a real one-board
check.

## SPB 25.1 P001 validation

- Allegro DRC ran with Chinese and English menus. The installed PCB examples
  produced clean results and boards with DRC and connectivity violations.
- The installed Capture `example` project opened and closed the Design Sync
  preview. Its linked board had zero connectivity differences. A deliberately
  incompatible board exposed Capture's `ORCAP-2426` failure and produced raw
  packager logs.
- The installed `stabosc9` transient PSpice profile produced a solver log and
  waveform. The reported 0.193 W produced both verdicts under two limits.
- DFM verified the requested constraint set on the testpoint tutorial board
  and collected its DRC Browser report. The report lacked DFM counts. Aurora
  Impedance reached the start action during diagnostic testing. Both need
  prepared projects that produce the required results.
- A complete Chinese and English acceptance run for all nine checks, including
  digital and mixed-signal PSpice fixtures, remains outstanding.
