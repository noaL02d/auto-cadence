# Third-party notices

The C++ core has **no bundled third-party source code** and no external
runtime dependency beyond the C++20 standard library and the operating
system.

- JSON parsing/serialization, the workflow DSL, the expression evaluator,
  the interpreter, the planner, the recorder and the CLI are implemented in
  this repository.
- The optional Windows helper `ac-agent.exe` links only against operating
  system components: Win32 (`user32`, `gdi32`, `shlwapi`, `psapi`), GDI+,
  OLE/COM and UI Automation (`uiautomationcore`, `ole32`, `oleaut32`).
- No Qt, MaaFramework, nlohmann/json, ANTLR or other library is vendored.
  The `vision` driver is an explicit extension point; integrating a vision
  runtime later would add its own license notice here.
- The Windows agent is derived from the previous CadenceAuto implementation
  in this project and remains under the project's own licensing terms.

If you add a dependency, record its name, version, URL and license in this
file and in the build scripts.
