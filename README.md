# 番茄钟

基于 C++ 极致优化的番茄钟，适合想快速上手、不喜欢复杂界面的人，软件运行时内存占用仅需1MB


## 目录

```
src/main.cpp            窗口、托盘宿主、设置读写
src/view.cpp            主界面和设置页
src/tray.cpp            通知区域图标和菜单
src/clock.hpp           单段计时
src/pomodoro.cpp        番茄循环，目前由测试使用
tests/pomodoro_test.cpp
app.rc                  图标资源
app.manifest            Per-Monitor V2 DPI，按启动时的用户权限运行
build.bat
CMakeLists.txt
```
