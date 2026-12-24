<p align="center">

## NOVA GX9 v15.4.1

**本页提供完整 SD 卡三件套（`GX9LDR.BIN`、`NOVAUI.BIN`、`NOVALUTS.BIN`）与一键运行包。首次全新安装所需的替换固件 `GX9__V15.bin` 请到 [v9.0 的 Assets](https://github.com/xwx-maker/nova/releases/tag/nova-gx9-v9.0#release-assets) 下载。** [v15.4.1 完整更新说明](gx9-studio/RELEASE_NOTES_v15.4.1.md) · [GitHub Releases](https://github.com/xwx-maker/nova/releases/tag/nova-gx9-v15.4.1)

  <img alt="NOVA GX9 v15.3 — 极简控制中心与双面板同屏、三边跟手手势、全局质感+单卷调整、系统容量环、构图线与日版 GX7MK3 支持" src="docs/gx9-studio/images/v15_3_dual.png" width="900">
</p>

<h1 align="center">NOVA GX9 v15.4.1 — Panasonic LUMIX DC-GX9 / GX7MK3 实时 3D LUT、胶片光学质感与 Studio 创作系统</h1>

<p align="center">
  <b>基于 <a href="https://github.com/frxncyyy/nova">frxncyyy/nova</a>（GX80/GX85）与 <a href="https://github.com/hoangphi01/novax9">hoangphi01/novax9</a>（DC-GX9 持久化引导）深度融合重构</b><br/>
  <sub>极简 3×3 控制中心与双面板同屏 · 三边实时跟手滑动/吸附 · 全局质感 + 冷边 + 单卷独立调整 · 系统 SD 容量环 · 构图辅助线 · 日版 DC-GX7MK3 支持</sub>
</p>

<p align="center">
  <img alt="Model: DC-GX9 / DC-GX7MK3 (MC282)" src="https://img.shields.io/badge/机型-DC--GX9%20%2F%20DC--GX7MK3%20(MC282)-d2ab52?style=flat-square">
  <img alt="Firmware: v1.5 (0x0151)" src="https://img.shields.io/badge/底包固件-v1.5%20(0x0151)-3fb950?style=flat-square">
  <img alt="Release: NOVA GX9 v15.4.1" src="https://img.shields.io/badge/版本-NOVA%20GX9%20v15.4.1-f47e2c?style=flat-square">
  <img alt="UI: 简体中文 / English" src="https://img.shields.io/badge/界面-简体中文%20%2F%20English-8b72c4?style=flat-square">
  <img alt="License: AGPL-3.0" src="https://img.shields.io/badge/许可-AGPL--3.0-c8625c?style=flat-square">
</p>

<p align="center">
  <a href="#v153-重磅更新说明">v15.3 重磅更新</a> ·
  <a href="#v152-重磅更新说明">v15.2 历史更新</a> ·
  <a href="#v150-全新界面与功能展示">界面与功能展示</a> ·
  <a href="#核心功能亮点">核心功能</a> ·
  <a href="#文件下载与校验">文件下载与校验</a> ·
  <a href="#完整安装与操作指南">安装指南</a> ·
  <a href="#按键与触摸操作速查">操作速查</a> ·
  <a href="#重要注意事项与故障恢复">注意事项</a> ·
  <a href="#免责声明与开源许可">免责声明</a> ·
  <a href="#english-overview">English</a>
</p>

---

> [!WARNING]
> **本分支（`nova-gx9`）仅限 Panasonic LUMIX DC-GX9（日版 GX7 Mark III，内部代号 `MC282`，官方固件 v1.5 / `0x0151`）！**
> - **绝对禁止**用于 GX80 / GX85 / GX7 Mark II（`MC262`）或其他松下机型，刷错机型将直接导致变砖！
> - GX80 / GX85 用户请切换回本仓库的 `main` 分支（原版 [frxncyyy/nova](https://github.com/frxncyyy/nova)）。
> - 首次全新安装需解锁 EEPROM 签名策略并刷写一次修改版引导固件 `GX9__V15.bin`（**两道下划线**），刷机前请务必完整阅读[重要注意事项与故障恢复](#重要注意事项与故障恢复)。

---

<a id="v153-重磅更新说明"></a>
## v15.4.1 更新说明

新增新年、圣诞和 Lumix叠加三款直出水印，横竖拍按短边统一尺寸。原有五款水印字号加大一档。[查看更新说明](gx9-studio/RELEASE_NOTES_v15.4.1.md) · [下载升级包](gx9-studio/dist/NOVAX9-Studio-v15.4.1-SDCard.zip)

## 〇、v15.3 重磅更新说明（相比 v15.2）

完整版更新日志、对比表、验证记录与校验见 [gx9-studio/RELEASE_NOTES_v15.3.md](gx9-studio/RELEASE_NOTES_v15.3.md)。

> [!IMPORTANT]
> **从 v15.2 / v15.1 / v15.0 / v14.1 升级到 v15.3，必须同时替换 SD 卡根目录的 `GX9LDR.BIN` 与 `NOVAUI.BIN`（本仓库与 Release Assets 已完整提供 `GX9LDR.BIN`、`NOVAUI.BIN`、`NOVALUTS.BIN` 三个加载文件）**，然后**拔掉相机电池等待约 30 秒冷启动**。旧版 `GX9CFG.BIN` 100% 向后兼容。

1. **全新极简半透明「控制中心」+ 长按 `DISP` 双面板同屏 + 三边实时跟手手势**：
   - 取景态 **长按 `DISP`** 同时展开右侧 3×3 极简控制中心（胶卷/浓度/水印、色彩密度/对比度/颗粒、HDF/高光滚降/暗角）与左侧胶片预览；
   - 面板内收紧贴屏幕两侧 48px 4:3 黑边，并自动隐藏其余 HUD 要素与硬件叠加层，半按快门立即退出；
   - 支持 **左缘右滑胶片预览 / 右上电池 EV 区左滑控制中心（避开原厂 Fn 标签）/ 顶缘下滑跟手下拉 NOVA 主菜单**，松手按距离与速度平滑吸附或回弹，原厂 `Q.MENU` 自动让位。
2. **主页视觉重构 & 界面精简优化**：标题更名为 **`NOVA GX9`**，6 张主页卡片去除小字/圆点/箭头并居中排版；左下胶片简介去除冗余参数文字，改用大号字体水平与垂直居中展示。
3. **菜单重组：「系统」页彩色环形 SD 容量图 + 「拍摄辅助」构图线子菜单**：原工具页升级为「系统」页并用彩色环形图显示 SD 卡剩余容量；「显示」移入系统首行、「屏显校色」移入显示；「拍摄辅助」独立子菜单整合水平仪开关与 5 种构图辅助线（关闭 / 三分法 / 4×4 网格 / 对角线 / 黄金分割）。
4. **「质感」全局生效 + 「调整」单卷独立保存 + 暗角移入质感 & 新增「冷边」**：质感除浓度外全部作用于全局 LUT，暗角移入质感并新增灰青色调「冷边」；调整页与三向色轮/HSL 按每支 LUT 独立保存。
5. **全菜单双波轮加速 & 核心 BUG 修复**：后波轮上下切栏目、前波轮直接调值与开关；修复极简 HUD M 档 EV 值不变 BUG 与色彩分级波轮分配相反 BUG；极简 HUD 水平仪引入局部脏矩形补帧提速。
6. **「屏显校色」所调即所得 + 实拍图对照**：按 `DISP` 载入最近一张实拍 JPEG 缩略图，长按 `DISP` 全屏查看。
7. **新增日版支持（DC-GX7MK3）**：原生兼容国际版 DC-GX9 与日版 DC-GX7MK3（`MC282` v1.5）。

<p align="center">
  <img alt="NOVA GX9 v15.3 精简主页（放大居中胶片说明）" src="docs/gx9-studio/images/v15_3_home.png" width="48%">
  <img alt="NOVA GX9 v15.3 系统页（彩色环形 SD 容量图）" src="docs/gx9-studio/images/v15_3_system.png" width="48%">
</p>
<p align="center">
  <img alt="NOVA GX9 v15.3 长按 DISP 双面板同屏（紧贴两侧 48px 黑边）" src="docs/gx9-studio/images/v15_3_dual.png" width="48%">
  <img alt="NOVA GX9 v15.3 拍摄辅助子菜单（水平仪 + 构图辅助线）" src="docs/gx9-studio/images/v15_3_assist.png" width="48%">
</p>

---

<a id="v152-重磅更新说明"></a>
## 〇(补)、v15.2 历史更新说明（相比 v15.1）

完整版更新日志、对比表、验证记录与校验见 [gx9-studio/RELEASE_NOTES_v15.2.md](gx9-studio/RELEASE_NOTES_v15.2.md)。

> [!IMPORTANT]
> **从 v15.1 / v15.0 / v14.1 升级到 v15.2，必须同时替换 SD 卡根目录的 `GX9LDR.BIN` 与 `NOVAUI.BIN`（本仓库已完整提供 `GX9LDR.BIN`、`NOVAUI.BIN`、`NOVALUTS.BIN` 三个加载文件）**，然后**拔掉相机电池等待约 30 秒冷启动**。旧版 `GX9CFG.BIN` 100% 向后兼容。

1. **全新「调色盘」& 达芬奇风格「三向色彩分级」色轮**：整合 8 通道 HSL 与全新阴影/中间调/高光三向色轮（BT.601 零浮点实时渲染），联动矢量示波器。
2. **全新「质感」胶片光学引擎**：在应用浓度、胶片颗粒（新增 EV/ISO 动态联动）与胶片自动白平衡基础上，新增 **高光滚降 (0–9)**、**色彩密度 (-9~+9)**、**HDF 高光柔化 (0–9)**（纯 Y 通道零色偏光学柔焦）与 **仅色度降噪**开关。
3. **全新「极简 HUD 边缘水平仪」& 四向横竖拍自适应**：无刻度极简边缘双轴水平仪（`±0.5°` 变绿、大号 `15×12` 圆点与空心环内圆等大），修复竖拍不旋转 BUG，自动适配横拍/倒置/左右竖拍四方向，并在「显示」设置新增独立开关。
4. **原厂水平仪 0 缝隙无缝衔接**：精修 11 处指令补丁（240 组 ARM Unicorn 仿真通过），截短中段白线外端并拉长俯仰黄/绿线，4:3 与 16:9 横竖拍居中时 0 缝隙、0 重叠。
5. **连拍防重入保护 & 原厂槽位双图标隐藏**：新增 `gx9_burst.h` 连拍保护与 `gx9_vfmt.h` 原厂 slot-90 双图标按需隐藏，继承 v15.1 M 档实时 EV 与 HUD 视觉优化。
6. **单一大字库 4-bit AA 重构 + 彻底根治实机乱码 + 释放 101 KiB 内存**：删除小两号字库，仅保留最大号 24.5pt 4-bit AA 完整字库（515 字 0 缺字，`218,680 B`），移除「界面大小」选项；关闭 `-flto` 并将 16 KiB + 12 KiB 任务栈物理隔离至 `.bss` 顶部 `.stacks` 段，彻底消除实机页面标签乱码（`??`/空白），RAM 安全余量暴涨至 **88.1 KiB**。

---

<a id="v150-重磅更新说明"></a>
## 一、v15.0 基础架构更新说明（相比 v14.1）

完整版更新日志、技术指标与对比见 [gx9-studio/RELEASE_NOTES_v15.0.md](gx9-studio/RELEASE_NOTES_v15.0.md)。

> [!IMPORTANT]
> **从 v14.1 / v12.0 升级到 v15.0，必须同时替换 SD 卡根目录的 `GX9LDR.BIN` 与 `NOVAUI.BIN`（两个文件）**，然后拔电池等待约 30 秒冷启动。旧版 `GX9CFG.BIN` 与 `NOVALUTS.BIN` 均 100% 兼容保留。

1. **取景长按 `DISP` 直达 & 半透明左侧纵向胶卷预览页**
   - 正常取景态（原厂界面与极简 HUD 均支持）**长按 `DISP`** 直接呼出左侧 `248×432` 极简半透明纵向 LUT 列表；短按 `DISP` 仍正常切换原厂显示信息。
   - 取消旧版底部胶卷横幅，预览页 `↑/↓` 或波轮实时切胶卷、选中后按 **`→`** 直达「胶卷微调」，调完按 `DEL` 无缝回到预览页。
2. **全新主菜单布局、按键与无感浏览逻辑**
   - 主页按 **`DISP`** 进入胶卷预览页，按 **`Fn1`** 进入胶卷架；原浓度卡片移入微调页，原位置拆分为并排 **「胶卷架」** 与 **「个性化」** 双入口。
   - **胶卷架无感浏览**：浏览切换或单击胶卷不触发 LUT 加载，仅按 **`SET`**（或双击）才应用；按 **`DISP`** 可直接切入半透明预览页；主菜单在 `LUT 关` 时切胶卷不再误启用 LUT。
3. **胶卷微调重构 & 新增机内真实「胶片光晕 (Film Halation)」**
   - 整合 **应用浓度**、**微调对比度**、**微调饱和度**、**胶片颗粒**（从工具移入）、**胶片光晕 (0–9)** 与 **胶片白平衡**，移除微调色温/色调。
   - 胶片光晕基于零浮点流式高斯高光散射算法（仅占 1.4 KiB BSS，暗区零开销跳过），为直出 JPEG 夜景灯具与强高光边缘渲染真实的暖红橙胶片乳剂晕光，同时保护亮部核心不偏色。
4. **独立「个性化」页 & `LUMIX` 居中白框水印**
   - 将 **主题颜色（8 色直点色板）**、**直出水印开关**、**水印编辑** 独立成「个性化」页面；「显示」设置精简为 6 项免滚动列表。
   - 居中白框新增 **LUMIX（红 L 标）** 与 **M43** 双徽标切换；关闭 LUT 或浓度为 0 时水印不带无效胶卷名。
5. **exFAT 原名 `.cube` 直读 + 「LUT 管理」+ 机内一键 `33位 → 17位 / 9位` 转换**
   - 修复 exFAT 卡长文件名 `.cube` 无法识别的问题，直接将任意原名 `.cube` 拖入 SD 卡 `LUTS/` 即可识别。
   - 工具页新增 **「LUT 管理」**：支持逐个启用/关闭 SD 卡 LUT（仅启用项出现在胶卷架和预览页）、实时显示每个文件的维度标签（`33位` / `17位` / `9位`），并支持 **`←/→` 选 17位/9位 + `DISP` 一键批量转换**（17 位提速 ~8× 且 95%–98% 节点完全一致；9 位提速 ~50× 秒切）。
   - **零闪烁纯黑屏转换进度条**：机内转换期间双 OSD 缓冲自动切入纯黑屏 + 居中平滑进度条，彻底消除计算期屏幕闪烁。
   - **「我的 LUT」按名称排序 + `Fn1` 机内重命名**：胶卷架我的 LUT 严格按名称 A→Z 排序，按 **`Fn1`** 弹出 4×10 机内键盘即可重命名导入的 LUT 并持久保存。
6. **全新「屏显校色」（24 色 sRGB 色卡 + 15 轴 RGB + `Fn1` LCD 实时 RAM 调整）**
   - 工具页新增 24 块 sRGB 标准色卡与 16 级灰阶，支持 15 项 ±50 精调（含 R/G/B 独立 Gain / Offset / 饱和度）及后屏 `Fn1` 实时 LCD 临时微调（附离线手机对照页 [`cal_phone_chart.html`](gx9-studio/tools/cal_phone_chart.html)）。
7. **原厂直方图压缩优化 & 极简 3:2 HUD 打磨**
   - 内存中将松下原厂直方图高度减半并拓展下边界，与极简 3:2 HUD 完美融合；优化左栏字体抗锯齿、双行 `A / WB`、M 档测光偏差与闪光灯/测光图标绑定。

---

<a id="v150-全新界面与功能展示"></a>
## 二、v15.0 全新界面与功能 1:1 渲染展示

### 1. 主菜单重构 & 半透明左侧纵向胶卷预览（取景长按 `DISP` 直达）
<p align="center">
  <img alt="NOVA GX9 v15.0 全新主菜单（胶卷架 + 个性化双卡片）" src="docs/gx9-studio/images/v15_home.png" width="48%">
  <img alt="NOVA GX9 v15.0 半透明左侧纵向胶卷预览页" src="docs/gx9-studio/images/v15_peek_vertical.png" width="48%">
</p>

### 2. 胶卷微调（浓度 / 颗粒 / 胶片光晕）& 独立个性化页面
<p align="center">
  <img alt="NOVA GX9 v15.0 胶卷微调（新增胶片光晕、移入浓度与颗粒）" src="docs/gx9-studio/images/v15_finetune_halation.png" width="48%">
  <img alt="NOVA GX9 v15.0 独立个性化页（8色主题与水印）" src="docs/gx9-studio/images/v15_personalization.png" width="48%">
</p>

### 3. LUT 管理、一键 `33位 → 17/9位` 加速转换与零闪烁纯黑屏进度条
<p align="center">
  <img alt="NOVA GX9 v15.0 LUT 管理与一键转换" src="docs/gx9-studio/images/v15_lut_manager.png" width="48%">
  <img alt="NOVA GX9 v15.0 零闪烁纯黑屏转换进度条" src="docs/gx9-studio/images/v15_cvt_progress.png" width="48%">
</p>

### 4. 胶卷架「我的 LUT」按名称排序 & `Fn1` 机内重命名键盘
<p align="center">
  <img alt="NOVA GX9 v15.0 胶卷架我的LUT（按名排序 + Fn1重命名 + DISP预览）" src="docs/gx9-studio/images/v15_shelf_mylut.png" width="48%">
  <img alt="NOVA GX9 v15.0 机内 LUT 重命名虚拟键盘" src="docs/gx9-studio/images/v15_rename_keyboard.png" width="48%">
</p>

### 5. 24 色 sRGB 屏显校色（15 轴 RGB 精调）& 工具 / 显示页
<p align="center">
  <img alt="NOVA GX9 v15.0 24色 sRGB 屏显校色" src="docs/gx9-studio/images/v15_cal_chart.png" width="48%">
  <img alt="NOVA GX9 v15.0 15轴 RGB 独立增益偏移饱和度" src="docs/gx9-studio/images/v15_cal_rgb.png" width="48%">
</p>
<p align="center">
  <img alt="NOVA GX9 v15.0 工具页" src="docs/gx9-studio/images/v15_tools.png" width="48%">
  <img alt="NOVA GX9 v15.0 精简显示设置与取景操作指引" src="docs/gx9-studio/images/v15_display_settings.png" width="48%">
</p>

### 6. 极简 3:2 哈苏取景 HUD & 零拉伸 `LUMIX` / `M43` 直出画框水印
<p align="center">
  <img alt="NOVA GX9 v15.0 极简 3:2 取景 HUD" src="docs/gx9-studio/images/v15_hud_minimal.png" width="48%">
  <img alt="NOVA GX9 v15.0 居中白框 LUMIX 徽标直出水印实样" src="docs/gx9-studio/images/v15_wm_lumix_frame.png" width="48%">
</p>

### 7. DC-GX9 实机屏摄与机内直出原片
<p align="center">
  <img alt="DC-GX9 实机主菜单界面" src="docs/gx9-studio/images/real_gx9_home_ui.jpg" width="48%">
  <img alt="DC-GX9 实机专业调整页与硬件透明实时取景窗" src="docs/gx9-studio/images/real_gx9_adjust_liveview.jpg" width="48%">
</p>
<p align="center">
  <img alt="DC-GX9 实机直出水印设置界面" src="docs/gx9-studio/images/real_gx9_watermark_ui.jpg" width="48%">
  <img alt="DC-GX9 机内直出实拍原片：极简白框 + 自动 EXIF" src="docs/gx9-studio/images/real_sooc_slim_frame.jpg" width="48%">
</p>

---

<a id="核心功能亮点"></a>
## 三、核心功能亮点（NOVA GX9 v15.0）

| 模块 | 能力说明 |
|---|---|
| **实时 9×9×9 硬件 3D LUT** | 内置精选 7 大胶卷分类（富士 / 柯达 / 彩色负片 / 电影胶片 / 彩色反转 / 黑白 / 拍立得）+ 最多 24 个自定义 `.cube`，实时直通 Venus Engine 取景与直出 JPEG，不改 RAW |
| **半透明纵向预览 & 快速微调** | 取景长按 `DISP` 直达左侧半透明 LUT 列表，`↑↓` 实时换卷、`→` 一步进微调；胶卷架无感浏览仅 `SET` 应用 |
| **机内胶片颗粒 & 胶片光晕** | 零浮点 YUV 直出管线：多档胶片颗粒 + 真实红橙乳剂胶片光晕（0–9 档）+ Q16 光学暗角 + 8 色段 HSL + 专业曲线调整 |
| **LUT 管理 & 机内降维加速** | exFAT 长文件名 `.cube` 直读、独立启用筛选、按名 A→Z 排序、`Fn1` 机内键盘重命名、一键 33→17/9 位无闪烁黑屏转换 |
| **3:2 极简 HUD & 压缩直方图** | 3:2 屏幕左右黑边布局（4:3 画面零裁切）、苹果 1% 电量环、压缩原厂直方图、Fn 抽屉自动避让、M 档测光偏差与闪光/测光绑定 |
| **屏显校色 (24色 sRGB)** | 24 块标准色卡 + 16 级灰阶 + 15 轴 RGB 精调 + 后屏 `Fn1` 实时 LCD 临时校准 |
| **零拉伸直出画框水印** | 20MP 双条带 0.000% 几何畸变、Futura-Medium 抗锯齿字库、居中白框（支持 `M43` / `LUMIX` 徽标）、横竖拍自适应与实时 EXIF |

---

<a id="文件下载与校验"></a>
## 四、文件下载与校验（v15.4.1）

可直接在本仓库 [`gx9-studio/dist/`](gx9-studio/dist/) 或 **[GitHub Releases (nova-gx9-v15.4.1)](https://github.com/xwx-maker/nova/releases/tag/nova-gx9-v15.4.1)** 下载（已完整包含 SD 卡全部三个加载文件）：

| 文件 | 大小 | SHA-256 | 说明 |
|---|---:|---|---|
| [`GX9LDR.BIN`](gx9-studio/dist/GX9LDR.BIN) | 171,432 B | `34844b8e3ee44a93f8b279d451e89f055e7e2cf21d710b1a9702d9bd18c0cee9` | v15.4.1 主程序 |
| [`NOVAUI.BIN`](gx9-studio/dist/NOVAUI.BIN) | 220,984 B | `9614bd1f4585ced6bea5b1b2749368b92bd9b676b6e189a4f5223a3c343cb71b` | v15.4.1 字库与界面资源 |
| [`NOVALUTS.BIN`](gx9-studio/dist/NOVALUTS.BIN) | 721,120 B | `bd14acf9eec5be24b6e6ba1f49c0d7b253ea66fe0b229aa640fe01d9875343a8` | 内置胶卷库，与 v15.3 相同 |
| [`NOVAX9-Studio-v15.4.1-SDCard.zip`](gx9-studio/dist/NOVAX9-Studio-v15.4.1-SDCard.zip) | 665,516 B | `9f0085259e2159f36d16afd7eb3f3861244ad87d2ade33e10f7c647576477449` | SD 卡升级包，包含上述三个文件 |
| `GX9__V15.bin` *(见 [v9.0 Releases](https://github.com/xwx-maker/nova/releases/tag/nova-gx9-v9.0#release-assets))* | 26,214,912 B | `e74d9bc906cd3903207fbefec05dc2f759d2cf3f8c65ae8a55c831ad836cc918` | 首次全新安装用的修改版引导固件（仅需刷一次） |

### 下载后校验命令（macOS / Linux）
```bash
shasum -a 256 -c SHA256SUMS.txt
```

---

<a id="完整安装与操作指南"></a>
## 五、完整安装与操作指南

### 情况 A：你已经刷过 `novax9` 引导固件（无需再刷机，30 秒升级到 v15.4.1！）

1. 下载 [`NOVAX9-Studio-v15.4.1-SDCard.zip`](gx9-studio/dist/NOVAX9-Studio-v15.4.1-SDCard.zip)（或单独下载 **`GX9LDR.BIN`**、**`NOVAUI.BIN`**、**`NOVALUTS.BIN`**），将它们复制到 SD 卡根目录覆盖旧版（请先备份原有 `GX9LDR.BIN`、`NOVAUI.BIN` 和 `GX9CFG.BIN`）。
2. *(macOS 用户强烈建议)* 清理隐藏文件并安全弹出：
   ```bash
   rm -f /Volumes/你的卡名/._* /Volumes/你的卡名/GX9BOOT.RUN && sync
   ```
3. **关键：冷启动一次！** GX9 电源开关属于软关机，内存不会清空。更换后请**拔掉相机电池等待约 30 秒**，再装回电池与 SD 卡开机，新版 **NOVA GX9 v15.4.1** 即会自动加载。

---

### 情况 B：原厂 DC-GX9 v1.5 全新首次安装（共 6 步，务必按顺序执行！）

```mermaid
flowchart TD
    S1["1. 核对机型与电量<br/>DC-GX9 (MC282) · 官方 FW v1.5 · 满电"] --> S2["2. 机内格式化 SD 卡<br/>进入工程模式 ROM BACKUP (DSC→SD)"]
    S2 --> S3["3. 电脑备份原厂母版 + 解锁策略<br/>python3 gx9_setpolicy.py --emit-edited"]
    S3 --> S4["4. 写回解锁后的 GX9F.TXT<br/>工程模式 ROM BACKUP (SD→DSC)"]
    S4 --> S5["5. 刷入修改版引导固件 GX9__V15.bin<br/>按住回放键(▶)开机触发 1.6 更新，完成后仍显示 1.5"]
    S5 --> S6["6. 拷贝 SD 卡运行时文件并冷启动<br/>GX9LDR.BIN + NOVAUI.BIN + NOVALUTS.BIN"]
    S6 --> OK(["开机 1 秒后长按 MENU/SET 呼出 NOVA GX9，长按 DISP 直达胶卷预览"])
    S4:::risk
    S5:::risk
    classDef risk fill:#3a261b,stroke:#d2ab52,color:#fff;
```

#### 第 1 步：核对机型、固件版本与电量
- 进入相机菜单 **设置 → 版本显示**，确认机身固件严格为 **Ver. 1.5**（如低于 1.5，请先去松下官网升级官方 v1.5）。
- 确认机身电池**满电（3 格满）**，准备一张稳定的 SD 卡（建议先在 **GX9 机内格式化**）。

#### 第 2 步：进入 GX9 服务模式并备份出厂 EEPROM（`DSC → SD`）
1. 相机关机，插入已机内格式化的 SD 卡，将顶部模式转盘拨至 **`P` 档**。
2. **同时按住**：`右方向键（WB）` + `回放键（▶）` + `AF/AE LOCK` 键不放，拨动电源开关 **开机**。
3. 开机后松开上述按键，立即**同时按下**：`AF/AE LOCK` + `MENU/SET` + `左方向键`，进入工程菜单（如未进入，关机重试按键时机）。
4. 在工程菜单中找到 **`ROM BACKUP`** → 选择 **`DSC → SD`**，将本机原厂 EEPROM 备份到 SD 卡根目录（生成 `GX9F.TXT`、`GX9A.TXT`、`GX9U.TXT`）。
5. 完成后关机，取出 SD 卡插到电脑。

#### 第 3 步：永久保存原厂母版并生成解锁版 `GX9F.TXT`
1. **立刻将 SD 卡根目录下的 `GX9F.TXT`、`GX9A.TXT`、`GX9U.TXT` 完整复制到电脑安全位置永久备份！**（这是你未来恢复原厂策略的唯一母版）。
2. 在电脑终端运行 `gx9_setpolicy.py`，将 policy word `0xc00d` 由 `0x0000` 改为 `0x0001`（仅改 1 个字节）：
   ```bash
   python3 gx9_setpolicy.py --verify 你的备份目录/GX9F.TXT
   python3 gx9_setpolicy.py --emit-edited 你的备份目录/GX9F.TXT 你的备份目录/GX9F_policy1.txt
   python3 gx9_setpolicy.py --verify 你的备份目录/GX9F_policy1.txt
   python3 gx9_setpolicy.py --locate-policy 你的备份目录/GX9F_policy1.txt
   # 确认输出包含 policy byte 0x01 后，将其重命名为 GX9F.TXT 覆盖到 SD 卡根目录
   ```

#### 第 4 步：写回解锁策略（`SD → DSC`，仅需一次）
1. 将放有解锁版 `GX9F.TXT` 的 SD 卡插回 GX9，保持满电。
2. 再次按第 2 步的方法进入工程菜单 → **`ROM BACKUP`** → 选择 **`SD → DSC`**，等待写回完成并安全退出关机。
3. 取出 SD 卡，删除卡根目录上的 `GX9F.TXT` / `GX9A.TXT` / `GX9U.TXT`（电脑母版永久保留）。

#### 第 5 步：刷写修改版引导固件 `GX9__V15.bin`（仅需一次）
> [!CAUTION]
> **必须先完成第 4 步策略解锁，才能执行本步骤！刷机全程约 2 分钟，绝对禁止断电、关机、拔卡或碰任何按键！**
1. 从 **Releases** 下载 `GX9__V15.bin`，先核对 SHA-256 严格为 `e74d9bc906cd3903207fbefec05dc2f759d2cf3f8c65ae8a55c831ad836cc918`。
2. 确认文件名严格为 **`GX9__V15.bin`**（注意 `GX9` 与 `V15` 之间是**两条英文下划线**），复制到 SD 卡根目录。
3. **相机关机状态下满电插入 SD 卡，按住 回放键（▶）不放，再拨动电源开关开机**；此时屏幕会自动弹出固件升级提示，显示 **升级至 1.6 版本（Ver. 1.6）**（用于通过原厂版本号校验的引导包头）。
4. 确认升级，静待进度条走完且相机自动重启恢复正常取景画面。
5. **重要说明**：**更新完成后，进入相机菜单「版本显示」看到的机身版本仍然会显示为 `Ver. 1.5`——这是完全正常的现象，并非刷机失败！**
6. 关机取卡，**立刻删除 SD 卡根目录下的 `GX9__V15.bin`**（避免日后误触发升级提示）。

#### 第 6 步：拷入 SD 卡运行时文件并冷启动
1. 将 [`GX9LDR.BIN`](gx9-studio/dist/GX9LDR.BIN)、[`NOVAUI.BIN`](gx9-studio/dist/NOVAUI.BIN)、[`NOVALUTS.BIN`](gx9-studio/dist/NOVALUTS.BIN)（或解压 `NOVAX9-Studio-v15.0-SDCard.zip`）复制到 SD 卡根目录。
2. 插回 SD 卡，**拔掉电池等 30 秒再装回电池开机**（彻底冷启动）。
3. 进入正常取景界面约 1 秒后：
   - **长按 `MENU/SET` 键约 0.5 秒**进入 **NOVA GX9 v15.0 主菜单**；
   - **长按 `DISP` 键约 0.5 秒**直接呼出 **左侧半透明胶卷预览页**！

---

### 自定义 `.cube` 3D LUT 导入与加速指南

v15.0 全面支持 exFAT 与 FAT32 长文件名，**无需重命名**：
1. 在 SD 卡根目录新建 `LUTS` 文件夹，将任意标准 Adobe / DaVinci Resolve / LUMIX Lab 的 `.cube` 文件（最多 24 个）直接原名放入 `LUTS/`。
2. 进入 **工具 → LUT 管理**：
   - 可逐个勾选启用/关闭想要显示在胶卷架中的 LUT；
   - 如导入的是 33 位（约 1 MB）大文件导致切换偏慢，直接按 **`←/→`** 选择 **`17位`（高精无损 · 快 8×）** 或 **`9位`（极快秒切 · 快 50×）**，再按 **`DISP`** 一键机内转换为高速 LUT（转换时自动黑屏显示进度条，零闪烁）！
3. 在 **胶卷架 → 我的 LUT** 中，所有已启用的 LUT 自动按名称 A→Z 排序，按 **`Fn1`** 随时用机内键盘重命名。

---

<a id="按键与触摸操作速查"></a>
## 六、按键、波轮与全屏触摸操作速查

| 场景 | 实体按键 / 波轮 | 全屏触摸 |
|---|---|---|
| **呼出 NOVA GX9 主菜单** | 取景页长按 **`MENU/SET`**（~0.5 秒）；短按仍打开原厂菜单 | — |
| **取景直达胶卷预览** | 取景页（原厂 & HUD 均支持）长按 **`DISP`** 直接呼出半透明纵向 LUT 预览；短按 `DISP` 照常切换原厂显示 | — |
| **紧急退出 / 立即抓拍** | **半按快门**或按 **`DEL / Q.MENU`** 瞬间关闭菜单，绝不耽误拍摄与关机 | 点击左上角 **`◀ 返回`** |
| **半透明纵向胶卷预览页** | `↑↓` / 波轮实时切换胶卷（支持长按连滚）；`←` 切分类；**`→` 直接进当前胶卷微调**；`SET` 开关 LUT；`AE 锁` 收藏；`DISP / DEL` 退出 | 点击顶部切分类、点列表切换（再点进微调）、点底部进入微调、点右侧取景关闭 |
| **主菜单（Home）** | `↑↓←→` 移动焦点；波轮切胶卷（`LUT 关` 时仅浏览不自动开启）；**`DISP`** 进预览页；**`Fn1`** 进胶卷架；**`AE 锁`** 收藏；**`SET`** 进入子页或开关 LUT | 点胶卷两侧切卷、点胶卷罐开关 LUT、点「胶卷架 / 个性化 / 显示 / 调整 / 工具 / 胶卷微调」直达 |
| **胶卷架（无感浏览）** | `↑↓←→` 浏览分类与胶卷（**不实时应用**）；**`SET`** 确认应用并返回；**`DISP`** 切至胶卷预览页；在「我的 LUT」按 **`Fn1`** 重命名；`AE 锁` 收藏；`DEL` 返回 | 点分类切换、单击浏览（再点确认应用）、在「我的 LUT」点左下角 **`Fn1 重命名`** |
| **胶卷微调** | `↑↓` 选 6 项（浓度 / 对比 / 饱和 / 颗粒 / 光晕 / 白平衡）与保存/重置；`←→` / 波轮调节；`DISP` 预览；`DEL` 返回（从预览进则返回预览） | 拖动任意滑块或点击保存/重置按钮 |
| **LUT 管理（工具第 1 项）** | `↑↓` / 波轮选 LUT；`SET` 启用/关闭；**`←→`** 切换转换目标 `17位 / 9位`；**`DISP`** 一键批量转换；`Fn1` 扫描 `LUTS/`；`AE 锁` 全开/全关 | 点击任意行开关启用、点左侧目标栏切 `17/9位`、点 **`DISP 一键转换`** / 扫描 / 全开 |
| **个性化** | `↑↓` 选主题颜色 / 直出水印 / 水印编辑；`←→` / 波轮切换主题或开关；`SET` 进入水印编辑 | 直接点按左侧 8 色圆点即时换肤、点击右侧行或水印预览卡 |
| **屏显校色（工具第 5 项）** | `↑↓` 选 15 项参数；`←→` / 波轮调 ±50（长按加速）；`SET` 原色对比；`DISP` 放大色块；`AE` 重置；后屏 **`Fn1`** 进/出 LCD RAM 实时微调 | 拖动滑块、拖动右侧滚动条、点击 24 色块放大 |

---

<a id="重要注意事项与故障恢复"></a>
## 七、重要注意事项、安全保护与故障恢复

1. **严禁跨机型刷写**：`GX9__V15.bin` 与 `GX9LDR.BIN` 均硬编码验证 `DC-GX9`（`MC282`）与 `0x0151`（v1.5），请勿尝试在其他机型或非 v1.5 固件上操作。
2. **发现异响重启循环请立刻拔电池+拔卡！**：若任何异常导致相机反复重启且机身内部发出连续“咔哒”声（IBIS 机身防抖马达重复通电），**请立刻同时拔出电池与 SD 卡**，静置 20 秒后仅插电池开机检查。
3. **随时一键回归原厂**：**拔出 SD 卡（或删掉卡上 `GX9LDR.BIN`）即 100% 恢复原厂 GX9**；开机时**按住 `DISP` 键 1 秒**也会跳过加载直接进入原厂安全模式。
4. **3 次启动崩溃自动熔断**：程序内置 `GX9BOOT.RUN` 熔断器，若连续 3 次冷启动未完成初始化，会自动锁定跳过加载以保护机身；排除问题后删除卡上的 `GX9BOOT.RUN` 即可恢复。
5. **换卡 / 更新必须冷启动**：GX9 电源开关不会断掉 DRAM 供电；每次替换 `GX9LDR.BIN` 或 `NOVAUI.BIN` 后，请**拔电池等待约 30 秒**再装回开机，否则相机可能仍在运行内存中的旧版。
6. **关于机内回放与真实直出文件**：相机拍摄瞬间的快速预览与实际写入 SD 卡的 JPEG 走独立管线，评估胶片色彩、颗粒、胶片光晕、暗角与画框效果请以 **SD 卡保存的实拍 JPEG** 为准。
7. **从源码自行编译**：完整源码与构建脚本均在 [gx9-studio/](gx9-studio/) 目录（依赖 `arm-none-eabi-gcc`、`python3`，字库打包依赖 macOS `swift`）。
8. **彻底恢复原厂未解锁状态（回滚）**：将你在第 3 步永久保存的**原厂母版 `GX9F.TXT`** 拷回 SD 卡根目录，进服务模式执行 `ROM BACKUP → SD → DSC`，再刷回松下官方原版 v1.5 固件即可。

---

<a id="免责声明与开源许可"></a>
## 八、免责声明与开源许可

### 免责声明（Disclaimer）
本项目属于**非官方社区技术研究与开源移植作品**，与松下公司（Panasonic Corporation）无任何关联，亦未获得其任何授权或背书。修改相机固件、进入工程模式及运行第三方运行时均存在潜在硬件风险（包括但不限于数据丢失、失去官方保修或设备变砖）。本仓库与 Releases 提供的所有代码、工具、固件及文档均按“**现状（AS-IS）**”提供，**不附带任何明示或暗示的担保**。使用本项目所产生的一切后果与风险均由使用者本人自行承担。

### 开源许可与致谢（License & Credits）
- **许可证**：本分支（`nova-gx9` / NOVA GX9）采用 **[GNU Affero General Public License v3.0 (AGPL-3.0)](LICENSE)** 开源协议发布（任何修改或衍生版本若对外分发或提供网络服务，均须以 AGPL-3.0 协议同步公开完整源码；仓库内原有第三方字体/LUT 素材保留各自原协议，上游 `frxncyyy/nova` 原有部分遵循其原仓库协议说明）。
- **致谢**：
  - **[frxncyyy/nova](https://github.com/frxncyyy/nova)** — 原版 GX80 / GX85 NOVA 胶片模拟、9×9×9 硬件 3D LUT 与 `.cube` 架构；
  - **[hoangphi01/novax9](https://github.com/hoangphi01/novax9)** — 开创性的 DC-GX9（MC282）持久化引导加载器、`gx9_setpolicy.py` 解锁方案与安全架构；
  - 松下 Lumix 开源固件研究社区（`flickering-star/lumix-firmware-research`、`@Muyky`、`@FuchaZ`、`iampaulc/open-camera-firmware`）在 3D LUT 采集漏斗、SMP 缓存同步与底层逆向上的共享成果。

---

<a id="english-overview"></a>
## English Overview

**NOVA GX9 v15.0** is a major release for the **Panasonic LUMIX DC-GX9 / GX7 Mark III (`MC282`, firmware v1.5 / `0x0151`)**, compatible with the persistent SD loader from [hoangphi01/novax9](https://github.com/hoangphi01/novax9).

### Highlights in v15.0 (vs. v14.1)
- **Long-Press `DISP` Live Preview & Frosted Vertical LUT List**: Hold `DISP` in live view (stock or Minimalist HUD) or press `DISP` on Home / Film Shelf to open a minimalist semi-transparent vertical LUT selector on the left; press **`→`** to jump straight into Film Fine-Tune.
- **Redesigned Home, Non-Destructive Shelf & Dedicated Personalization**: Home splits into **Film Shelf (`Fn1`)** and **Personalization** (8 themes + Direct-Out Watermark + Watermark Editor with `M43` / `LUMIX` badges). Browsing on Film Shelf never applies LUTs until `SET` is pressed; browsing on Home when LUT is OFF never auto-enables it.
- **Film Halation Engine + Streamlined Fine-Tune**: Zero-FPU YUV specular warm red-orange film halation (`0..9`, 1.4 KiB BSS) alongside Strength, Contrast, Saturation, Film Grain, and Film WB.
- **exFAT Long-Filename `.cube` Support, LUT Manager & In-Camera `33 → 17 / 9`-pt Converter**: Drop original `.cube` files directly into `LUTS/`, toggle which LUTs appear on the shelf, sort My LUTs A–Z, rename them in-camera (`Fn1`), and batch-convert slow 33-pt LUTs to fast 17-pt (~8× faster, 95–98% exact) or 9-pt (~50× faster) on a **zero-flicker pure-black progress screen**.
- **24-Patch sRGB Screen Calibration & Compact Native Histogram**: 15-axis ±50 RGB calibration chart + live `Fn1` LCD RAM preview mode, plus halved native histogram height for cleaner 3:2 HUD framing.

### Upgrading from v14.1 / v12.0
Replace **both `GX9LDR.BIN` and `NOVAUI.BIN`** on your SD card root (or extract [`NOVAX9-Studio-v15.0-SDCard.zip`](gx9-studio/dist/NOVAX9-Studio-v15.0-SDCard.zip)), pull the battery for ~30 s (cold boot), power on, and hold `MENU/SET` (~0.5 s) or hold `DISP` (~0.5 s) for instant vertical LUT preview. Licensed under **[AGPL-3.0](LICENSE)**.
