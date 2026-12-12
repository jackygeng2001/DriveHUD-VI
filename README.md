# DriveHUD VI

A driving HUD for Larp on Windows x64. Choose digital speed, a single tachometer, or dual dials with the current gear and road speed inside the gauges. Passengers see speed only.

**[Download for Windows x64](https://github.com/jackygeng2001/DriveHUD-VI/releases/latest)** · [中文说明](#中文说明) · [Build from source](#build-and-test)

Maintained by [Jacky Geng](https://github.com/jackygeng2001). Based on [ForzaSpeedoVI](https://github.com/Suxto/ForzaSpeedoVI) by Suxto.

![Simulated HUD styles](preview.png)

DriveHUD VI is an independent community project. It is not affiliated with or endorsed by the game developer, publisher or Larp team. You must supply your own compatible copy of the game. The repository and release include no game files, artwork, saves or caches.

## Installation

**Target** — Larp AMD 4.6.1 with native mod loading and Xbox Series build 1.0.2.1. The HUD was tested in-game on this setup before the DriveHUD VI rename. The release build passed DLL loading and rendering tests. The previews use simulated data.

1. Close the game and download **DriveHUD-VI-v1.0.0-win64.zip** from [Releases](https://github.com/jackygeng2001/DriveHUD-VI/releases).
2. Extract the archive. Place only **DriveHUDVI.dll** in the launcher's **mods** folder, next to the **bin** folder. Create **mods** if needed.
3. Launch the game and press **F2**. The HUD appears when you enter a supported vehicle.

Keep an existing DriveHUDVI.ini when upgrading. Avoid loading ForzaSpeedoVI alongside DriveHUD VI, as this will show two overlays. To uninstall, close the game and remove DriveHUDVI.dll.

## Controls

Press **F2** in the game to open or close DriveHUD VI. The panel is also available on foot and when the HUD is off. Press the number shown beside a setting to cycle its value. You can use the number row or the numeric keypad with Num Lock on. Each change is saved immediately to DriveHUDVI.ini next to the DLL. Switching away from the game closes the menu. The game keeps running while the menu is open.

![DriveHUD VI settings](menu.png)

| Key | Setting | Values |
| --- | --- | --- |
| 5 | Style | Digital, Single dial, Dual dials |
| 6 | Position | Bottom right, Top right |
| 7 | Size | Small, Medium, Large |
| 8 | Units | km/h, mph |
| 9 | Show HUD | On, Off |

Defaults are Digital, Bottom right, Medium, km/h and On. Number keys change settings only while this panel is open. DriveHUD VI does not intercept game input. If you have customized bindings, keep 5–9 free while using this menu.

## Driving

Passengers see speed and units only. The same applies if the driver seat cannot be confirmed. The gauges hide on foot, on pause, on the map and when the game loses focus. Use the other position if a mission prompt overlaps the display.

In Dual dials, the left dial shows RPM in thousands with the gear in the center. The scale rounds up to the next thousand and the warning band begins at 90% of the engine limit. The right dial shows speed. Display presets are 200 km/h for heavy vehicles and selected utility classes, 240 for ordinary or unknown vehicles, 300 for selected performance models and 360 for selected supercars. Modifications retain the original model range. Above the scale, the needle stops at the last mark and the number keeps updating.

Single dial uses the original relative 0–8 tachometer with a digital speed readout. A dash indicates missing gear data. P and N are inferred from transmission state and speed. HB and BRK indicate the handbrake and brakes.

## 中文说明

这是独立的社区插件，与游戏开发商、发行商及 Larp 团队没有隶属或官方合作关系。请自备兼容的游戏副本。仓库和发布包均不包含游戏文件、美术资源、存档或缓存。

面向 Windows x64、支持加载插件的 Larp AMD 4.6.1 和 Xbox Series 游戏版本 1.0.2.1。改名前的版本已在这套环境中通过游戏内实测，发布版已通过 DLL 加载和渲染测试。预览图使用模拟数据。

退出游戏，在 [Releases](https://github.com/jackygeng2001/DriveHUD-VI/releases) 下载 DriveHUD-VI-v1.0.0-win64.zip。解压后只需把 DriveHUDVI.dll 放进启动器根目录下与 bin 同级的 mods 文件夹，然后照常启动。更新时保留已有的 DriveHUDVI.ini。请避免同时加载 ForzaSpeedoVI，以免重复显示。卸载时退出游戏并移出 DriveHUDVI.dll 即可。

按 **F2** 打开或关闭英文菜单。菜单打开时，按 **5** 切换无框数字、单盘和双盘，按 **6** 切换右下角和右上角，按 **7** 调整大小，按 **8** 切换公里或英里，按 **9** 显示或隐藏仪表。支持主键盘数字键和开启 Num Lock 的小键盘。改动立即保存，菜单关闭后数字键不再调整仪表。步行或仪表关闭时也可用 F2 打开设置。切出游戏自动关闭菜单。菜单不会暂停游戏，插件不会拦截按键。

默认右下角、中等大小、无框数字、公里每小时。乘客或驾驶位无法确认时只显示车速和单位。步行、暂停、地图及游戏失焦时隐藏仪表。若任务提示与仪表重叠，可换到另一角。

双盘左侧显示转速和挡位，右侧显示车速。按车型预设 200、240、300、360 km/h 四档量程，未知车型默认 240。量程不代表真实极速。改装车超过量程时，指针停在末刻度，数字继续显示实际车速。

## Build and test

Use an x64 Native Tools command prompt with Visual Studio 2022 and the Windows SDK.

~~~bat
cl.exe /nologo /MT /std:c++17 /EHsc /O2 /utf-8 /W3 /LD road.cpp /link /OUT:DriveHUDVI.dll gdiplus.lib gdi32.lib user32.lib ole32.lib
cl.exe /nologo /MT /std:c++17 /EHsc /O2 /utf-8 /W3 preview.cpp /link gdiplus.lib gdi32.lib user32.lib ole32.lib
preview.exe
~~~

The test executable uses simulated data and writes preview.png and menu.png. Live focus behavior, seat detection and model identification require in-game verification. The plugin reads vehicle data in the current process and draws transparent Windows overlays. It checks the game version before starting. Do not unload while running.

## Credits and license

DriveHUD VI is a modified work distributed under GPL-3.0-or-later. See LICENSE. Changes as of 2026-12-13 include the digital and twin gauges, driver and passenger modes, vehicle ranges, input controls, F2 settings panel, settings persistence, native window loop and rendering tests.

See [CREDITS.md](CREDITS.md) for upstream authors, projects and data sources.
