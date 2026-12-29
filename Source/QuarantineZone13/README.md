# Source 说明

- `QZObjectiveHUD.cpp`：HUD 状态机、流程控制、输入处理、资源与 QA 逻辑（对应原工程单文件实现的第 1 部分）。
- `QZObjectiveHUD_UI.inl`：Canvas 界面绘制部分，由 `QZObjectiveHUD.cpp` 末尾 `#include`，与原工程单文件实现等价。

> 仅为方便在 GitHub 网页阅读与上传而拆分；本地 UE 5.9 工程中为单文件 `QZObjectiveHUD.cpp`。
