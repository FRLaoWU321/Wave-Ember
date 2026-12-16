# Wave Ember 0.99.111 — VST3 测试版

Wave Ember 是一个频谱演化和声音交互效果器，适用于合成器、人声、
鼓和其他音频。此版适合试听与测试，尚未完成实际 DAW 的听感验收。

![Wave Ember 主界面](docs/images/wave-ember.png)

## 安装和构建

当前构建目标为 Windows x64 VST3，插件向宿主报告 0 样本延迟。

### 从源码构建

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载、CMake 3.22 或更高版本以及 Git。在 **Developer PowerShell for VS 2022** 中运行以下命令。

```powershell
git clone https://github.com/FRLaoWU321/Wave-Ember.git
Set-Location Wave-Ember
git clone --depth 1 --branch 9.0.2 https://github.com/juce-framework/JUCE.git external/JUCE
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target WaveEmber_VST3 --parallel 2
```

如果已有 JUCE 9.0.2 源码，可通过 `-DJUCE_DIR="C:/path/to/JUCE"` 指定路径。构建后的插件位于 `build/WaveEmber_artefacts/Release/VST3/Wave Ember.vst3`。将整个 VST3 文件夹放到宿主的扫描目录，或让宿主扫描该构建目录。

### 运行测试

从上述构建目录运行 C++ 自动测试。

```powershell
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
```

本地发布流程使用 `build.bat`。通过自动测试、素材回归和 pluginval 第 5 级后，脚本会替换 `Wave Ember-latest.zip`，并将日志写入 `logs`。该流程需要 Python、NumPy、`../pluginval.exe` 和六段本地参考录音。录音的目录和哈希见 [测试素材清单](Tests/fixtures/README.md)，公开仓库仅包含清单。

## 控件操作

在顶部选择声源、工厂预设或 A/B 槽。铜橙色曲线可编辑，青色图形显示实时输入。频谱上方可切换视图、冻结包络或复位曲线，底部可展开载波、分析和输出设置。

旋钮和滑块可按住 Shift 微调。单击数值框或聚焦后按 Enter、F2 输入数值，Enter 提交，Esc 或移开焦点取消。文本编辑时会保留输入草稿并继续显示宿主更新后的实际值。点击轨道在松手时跳到目标位置。双击旋钮面或滑块恢复该参数的默认值。顶部 UNDO 撤销插件内最近一次参数编辑，一次连续拖动计为一笔。

参数下拉选择同样可撤销。频段图上一次连续绘制记为一笔，即使拖动跨过多个频段。切换工厂预设或 A/B 前，已生效的拖动和绘制会结束并单独计入撤销，未提交的数值草稿和点击会取消。A/B 首次切换复制当前声音，之后每次切换均可用一笔撤销恢复槽位。工厂预设名后的星号表示当前槽的参数已偏离工厂值。

若宿主自动化使最近一笔编辑无法安全恢复，顶部会显示 SKIP。通常只跳过该笔历史。如果冲突的是 A/B 切换，SKIP 会保留当前槽及其声音，并清除切换前的撤销记录。保存工程会保存当前参数。宿主载入插件状态时，A/B 会从新载入的参数重新开始，旧数值草稿、拖动和等待松手的轨道点击会取消。

## 从原音色开始

1. 在音频轨插入 Wave Ember。新实例默认使用 Input / Direct：输入同时提供载波和调制包络，无需 MIDI，保留素材自身音高。要使用单路频谱演化，将 SOURCE MODE 设为 Off。
2. 首先设置 VOCODER BANDS（8–48 段）、BANDWIDTH、FILTER DETAIL、ATTACK 与 RELEASE；HOLD 在下方设置。新实例的 Even Coverage 在 Input / Direct 模式增加合成频段重叠，减少窄频陷落；内部载波和侧链保持 Detailed 的频段选择性，以保留短 Release 下的快速跟随。Broad、Detailed 和此前的 Full Coverage 保留原有声音。EVOLVE DEPTH / RATE 控制频段增益的自动运动，MAPPING MOTION 控制分析频段映射。MIX 控制干湿混合。
3. EDIT MAP 选择 Depth、Motion 或 Rate，在参数图上拖画各频段；
   也可以通过 SELECTED BAND 选择频段并精调。
4. NEW VARIATION 选择新的演化变化；BANDS 外的频段暂不生效，
   恢复相应频段数量时保留它们的设置。
5. EVOLVE STYLE 选择 Flow、Rhythm 或 Mutation。
   MOTION MODE 选择 Free 或 Host Loop，Loop Length 按四分音符拍数计。
   循环模式下各频段速度会取整为每个循环 1–4 次。

中央视图可以切换包络编辑图、输入频谱、演化滤波器模型和声码器频段布局。演化滤波器模型只对应演化路径的系数响应。声码器频段布局显示合成频移后的标称中心频率和带宽重叠，包含各频段宽度设置；它不是实际音频频谱、包络响应或输出增益曲线。

STABILIZE 是响度稳定程度，不是限幅器；OUTPUT 调整输出电平。Direct 模式中输入同时提供载波和调制，可能放大强弱差异；新实例默认开启 LOW KEEP 的 120 Hz 低频保留与 AUTO 极性，以及 DIRECT DYN 和 GUARD。它们可在对应页面调整或关闭。提高 STABILIZE 并在 STAB+ 中调整 MAX BOOST 可使稳定阶段更接近输入电平。补偿有响应时间，也可能放大噪声和峰值。
高强度设置可能显著增加电平，请从较低监听音量开始。

如果 Direct 模式削弱 Pluck 的起音，可以打开 ANALYSIS → DETAIL，在同一页面调整 TRANSIENT、TRANSIENT HP、TRANSIENT SENS 和窗口长度。较低的高通频率和较高的灵敏度会带回更多起音，也可能夸大峰值；按素材试听。 强 TRANSIENT 与 DIRECT DYN 同时使用时，输出可能超过 0 dBFS；可观察输出电平、降低 OUTPUT，或试听 STAB+ 页面的 SOFT CLIP。SOFT CLIP 会改变音色，且不保证真峰。

## 内部声源、MIDI 与侧链

SOURCE MODE:
- Off：只使用单路频谱演化。
- Internal Auto：使用内部声源，SOURCE PITCH 控制自动音高。
- Internal MIDI：由宿主 MIDI 驱动内部声源。支持最多八音和弦；
  松键有短释放时间。
- Sidechain：使用宿主侧链作为声源。
- Input / Direct：使用输入自身作为载波，通过分析、包络跟随和合成滤波器组重新塑形。无需和弦或音高识别，适用于单音、多音和鼓。它不是内部振荡器跟踪输入音高；频段处理仍会改变电平、相位和瞬态。

SOURCE WAVE 选择锯齿、方波、正弦或噪声。FUSION MODE:
- Vocode：输入音频的分频包络塑造声源；FUSION BLEND 从声源过渡至 vocoder；设为 1 可避免直接混入未调制的声源。
- Fusion：在输入塑造声源和声源塑造输入两种方向之间渐变。
COLOR 改变频段色彩，0 为中性。FACTORY 菜单项是参数设置动作，
选择时会重置频段乘数，支持宿主记录这些参数变化。

Sidechain 总线未启用时回退至单路演化。宿主将总线启用但未发送信号时，
插件无法可靠区分“无路由”和“有意静音”，界面显示 silent or unrouted。

## 状态与兼容

参数和变化编号随宿主工程保存。Host Loop 使用宿主拍点；宿主未提供拍点
时使用内部时钟和 120 BPM 回退速度。Free 从固定初始状态开始，不保存任意
中途位置。0.2.0 状态恢复时启用旧演化路径，保留原有默认音色；
选择新的 Rhythm/Mutation 样式时使用新路径。

## 0.99.68

新增 **Noise Veil** 工厂起点：让输入频谱塑造内部噪声载波，无需 MIDI，适合探索人声、鼓组和宽频纹理；噪声没有固定音高，低频单音可能明显变轻。自动音高提示说明了噪声与低八度振荡器的区别。实际预设通过人声、鼓组及静音泄漏离线检查，DAW 听感仍需确认。

## 0.99.67

MIDI Vocode 与 MIDI Fusion 顶部信号流提示直接显示音频和音符的参与关系，便于排查 MIDI 接法。新增两种模式的界面截图检查。声音处理与 0.99.66 相同。

## 0.99.66

MIDI 控制页的 CC64 延音与 CC66 抽选延音增加操作说明；新增 Chord Carrier 下延音控件可见、启用与取值的界面检查。声音处理与 0.99.65 相同。

## 0.99.65

Chord Carrier 工厂起点默认启用 MIDI CC64 延音踏板；松键后踏板可保持音符，抬起后释放。可在 MIDI 控制页面关闭。既有工程及其他预设的踏板设置不因更新而改变。

## 0.99.64

补充 Chord Carrier 的路由提示：需要同时发送音频和 MIDI；默认全湿设置下没有 MIDI 音符且释放尾音结束后输出静音。增加只有音频、只有 MIDI 和音符释放的回归检查。声音处理与 0.99.63 相同。

## 0.99.63

新增 **Chord Carrier** 工厂起点，使用 MIDI 演奏内部锯齿载波，由输入音频塑形；需要在宿主中同时把音频和 MIDI 发送给插件。预设使用 30 ms Release，支持最多八音复音。两段人声与鼓组的离线三音和弦测试检查了发声与松键释放；实际宿主路由和听感仍需验证。

## 0.99.62

修复宿主向 Freeze Modulator 布尔参数写入中间值时，保存与恢复前后报告值不一致的问题；参数 ID 和开关行为保持不变。增加中间值恢复回归，并通过曾复现问题的随机顺序 pluginval 第 10 级检查。

## 0.99.61

新增 **Balanced Carrier** 工厂起点：使用内部自动锯齿载波、Peak 检测和 30 ms Release。与 15 ms 的 Fast Carrier 相比，它在所测人声与鼓组上的短时电平变化较小，频谱跟随也较慢；两者可通过 A/B 比较，实际声音仍需在 DAW 中试听。

## 0.99.60

工厂起点菜单的提示说明应用时会重置参数和频段曲线，并提示先切到 B 与 A 比较；同时说明 Air Gentle 的高频加宽更温和。声音处理与 0.99.59 相同。

## 0.99.59

新增 **Air Gentle** 工厂起点：使用 Direct 声码器并将最高三个 Band Width 点设为 1.2，比 Air Coverage 的 1.5 更温和；选择后可直接在 Band Width 图上继续编辑。人声与鼓组离线测试的 7–12 kHz 能量提高约 2.8–3.3 dB，具体结果取决于素材。48 和 96 kHz 的录音检查使用升采样素材，实际 DAW 听感仍需确认。

## 0.99.58

GUARD 在持续静音的短间隙内更快回到待命，减轻间隙后突发强信号的首采样预增益；短暂过零不会触发待命。合成测试覆盖 50 ms 间隙和极弱持续低频；持续底噪可能使保护保持释放，GUARD 仍不是限幅器。实际 DAW 听感需确认。

## 0.99.57

修复切换回 Direct 时 LOW KEEP 启用时点随宿主缓冲区大小变化的问题。它现在在声源与处理路径的淡化完成后立即启用；现有工程在切换期间可能听到略有不同的过渡。新增 64、512 和 2048 样本缓冲区的切换回归。

## 0.99.56

修复 GUARD 待命限制可能压低极低电平持续输入的动态补偿：持续信号会逐渐释放待命限制，静音后重新待命。三种采样率的极低电平和静音后突发测试通过；微弱噪声也可能被识别为持续信号，实际 DAW 听感仍需确认。

## 0.99.55

加快 DIRECT DYN 的 GUARD 待命增益释放，修复 0.99.54 在部分 Pluck 起音上造成的电平降低，同时保留静音后突发输入的首采样保护。离线 Pluck、贝斯、人声和鼓组起音检查通过；实际 DAW 听感仍需确认。

## 0.99.54

DIRECT DYN 的 GUARD 在静音期间限制待命增益，并随输入能量平滑释放，减少静音后突发信号首采样受到的预增益。持续弱音仍可获得增益，GUARD 关闭时不改变此路径；开启 GUARD 的工程起音可能不同。它不是限幅器，实际 DAW 听感仍需验证。

## 0.99.53

调整 LOW AUTO 在 75% 干湿混合附近的极性判断，改善部分合成相位组合的低频相消；全湿与半湿两端沿用 0.99.52 的判断。新增 50% 和 75% 混合下的多素材低频回归。启用 LOW AUTO 的工程可能听到变化；实际 DAW 听感仍需验证。

## 0.99.52

LOW AUTO 根据干湿比例平滑调整极性判断：全湿时恢复 0.99.50 的判断响应，部分混合时保留 0.99.51 的分频相位改善。一段人声的短时电平变化回归到 0.99.50 水平，半湿 Pluck 及相位扫描检查通过；实际听感仍需在 DAW 中确认。启用 LOW AUTO 的工程可能听到不同结果。

## 0.99.51

LOW AUTO 进一步调整分频附近的极性判断，减轻部分半湿混合条件下的低频相消。合成相位扫描与 Pluck、人声、鼓组等离线素材检查通过；不同素材的电平运动仍可能改变，需在 DAW 中试听。已启用 LOW AUTO 的工程可能听到不同结果。

## 0.99.50

LOW AUTO 调整了分频附近的极性判断，减轻部分半湿混合条件下的低频相消。该判断仍是整体低频的折衷，不能保证每个频率都达到最佳；启用 LOW AUTO 的已有工程可能听到变化。

## 0.99.49

LOW AUTO 现在比较保留低频与输出混合信号的低频部分，避免高频瞬态干扰极性判断。在 Air Coverage、50% 混合的 Pluck 离线测试中，两个音符附近的低频相消明显减少；已有工程使用 LOW AUTO 时声音可能随之变化。

## 0.99.48

A/B 切换时，工厂菜单显示当前对比槽最近应用的预设名称，避免显示另一侧的预设。名称仅是当前界面会话中的操作记录，参数仍可自由编辑。

## 0.99.47

修复声码器关闭或侧链不可用时，频段布局提示被界面刷新自动切走的问题；现在可保留或重新选择该视图查看回退状态。

## 0.99.46

声码器关闭或侧链总线不可用时，频段布局视图明确显示当前使用演化处理，避免把未运行的声码器布局当作活动状态。

## 0.99.45

修复拖动频段曲线时切换视图可能让宿主自动化手势悬挂的问题；切换视图、预设、A/B 和批量编辑前会结束当前图形手势。

## 0.99.44

补充 A/B 与工厂预设对比的操作提示：先切到 B，再应用预设，然后切回 A 比较。Air Coverage 的素材回归增加短时电平和起音检查。

## 0.99.43

声码器频段布局现在跟随 SYNTH SHIFT 显示合成频段的标称位置，并淡化接近频率上限的频段；原有频谱和参数图含义不变。

## 0.99.42

应用 Air Coverage 时自动打开 Band Width 编辑曲线，直接显示并可调整高频频段宽度。

## 0.99.41

修复 Direct 模式开启载波噪声，并直接混入或监听载波时，持续噪声向宿主报告有限尾音的问题。完全由输入包络塑形的路径仍报告有限尾音。

## 0.99.40

Air Coverage 素材回归增加频段变化跟随检查。工厂预设菜单提示说明可在 CURVE 中选择 Band Width 查看并编辑高频宽度。

## 0.99.39

工厂预设菜单会显示本次打开界面后最近一次应用的预设名称；之后仍可自由编辑，重新选择同一预设可重新应用。

## 0.99.38

Air Coverage 增加 44.1、48、96 kHz 的频率扫描和人声、鼓组素材检查；48 和 96 kHz 素材由 44.1 kHz 录音带限升采样生成。音频处理没有改变。

## 0.99.37

新增 Air Coverage 工厂预设：使用 Direct 模式，并加宽最高的三个频段编辑点，减少高频陷落。高频能量可能明显增强，建议按素材调整输出并试听。预设可继续编辑；所用参数随工程保存。

## 0.99.36

增加 Direct 模式从 80 Hz 到 12 kHz 的频率覆盖扫描。BANDWIDTH 提示说明加宽可能缩小高频陷落，同时改变电平与选择性。48 kHz、24 段、单音扫描中，Even Coverage 在 10.8 kHz 附近仍有下降；加宽可改善这一测试点，具体声音需按素材试听。

## 0.99.35

短 Release 素材回归增加 Peak 检测器的人声与鼓组检查；界面提示说明 Peak 在短 Release 下可能产生更明显的电平起伏。音频处理没有改变。

## 0.99.34

Direct 默认设置的素材回归增加立体声鼓组的短时左右平衡检查，用 100 ms 窗口比较处理前后的左右电平差。音频处理没有改变。

## 0.99.33

LOW AUTO 的确认时间由输入活动驱动。输入停止而处理尾音继续时，不再根据已过期的输入相关性选择新的低频极性。

## 0.99.32

修复短音结束后 LOW AUTO 可能在静音中才作出极性决定的问题。静音不再累计确认时间；极短过零不会重置判断。LOW AUTO 提示增加等待与确认时间的说明。

## 0.99.31

LOW AUTO 在改变极性之前要求相关性方向持续约 30 ms，减少起音时因短暂证据改变而反复切换。自动纠正会相应稍晚生效；手动极性不受影响。人声离线素材中，默认设置下开启 TRANSIENT 时降低超过 0.5 dB 的起音帧从 3 个降至 0 个；实际听感仍需试听。

## 0.99.30

增加 Direct 默认设置的瞬态素材回归，对比 Pluck、鼓组与人声的起音和峰值；渲染保存在 logs/transient-study。界面标签测试改为等待实际刷新并在失败时打印状态。音频处理没有改变。

## 0.99.29

修复极高 MIDI 音符配合载波升八度时，被钳制成错误的高频强音的问题。有音高的内部载波接近奈奎斯特频率时平滑淡出，噪声声源保留。

## 0.99.28

内部 Triangle、Soft Saw、Soft Square、Organ 和 Fifth 波形的高次谐波接近奈奎斯特频率时平滑淡出，减少高音及弯音时的频谱突变。其余频段保持原有幅度。

## 0.99.27

降低 LOW AUTO 的相关性判断底限，让较低电平的素材也能选择降低相消的极性；静音仍保持等待，原有相关性死区保持不变。

## 0.99.26

修复工厂预设数量变化后素材试听工具无法找到菜单的问题；增加 Bass Anchor 和 Wide Pad 的素材渲染与基本输出检查。声音处理没有改变。

## 0.99.25

Direct 默认设置的素材回归增加 Pluck、人声和鼓组的起音跟随检查：比较 10 ms 电平上升幅度及整体电平变化相关性，帮助发现瞬态被明显削弱或动态跟随退化。该指标不能替代实际听感，声音处理本身未改变。

## 0.99.24

修复宿主以零采样音频块发送 MIDI 时丢失 Note Off / All Sounds Off 的问题。尾音报告根据当前 Release、Hold 和各频段倍率给出保守有限时长；Evolution/Direct 默认不再固定报告 100 秒，内部 MIDI 和真正可持续发声的路径仍报告无限尾音。宿主波形选项现在列出 Classic/Warm/Digital 三个音色库对应的波形，保留原有参数 ID 和选项序号。`build.bat` 加入两段人声、鼓组以及 Pad/Pluck/Bass 的素材回归门槛，结果保存在 logs。

## 0.99.23

扩展独立 VST3 宿主测试：通过宿主参数接口切到 Internal Auto、RMS 检测及实际 15 ms Release，保存并恢复插件状态，然后验证恢复后的实例仍可处理音频。两段人声与鼓组的离线对比表明，当前 15 ms Release 的相对电平变化总体低于 80 ms；试验性的双向短时电平补偿使第二段人声起伏增大，故未采用。此次版本不改变声码器 DSP 声音。

## 0.99.22

新增独立的 VST3 二进制宿主测试，直接从构建目录扫描、加载插件，创建与销毁编辑器，并在 44.1、48、96 kHz 下处理音频。测试检查新实例的 Direct 输出随输入的 220 Hz 音高变化，而不是输出无关的内部载波音高。该测试已纳入 `build.bat` 的常规测试门槛；它验证宿主加载与离线处理，仍不能代替 DAW 内的人工试听。

## 0.99.21

短 Release 且启用 RMS 检测时，非低频频段的上升能量跟随时间从 3 ms 调整为 2.5 ms。离线素材测量中，第一段人声的短时起伏从 3.19 降至 3.08 dB/10 ms，频段相关性从 0.521 升至 0.524；第二段人声和鼓组仍通过原有门槛。这个测量反映频谱变化与电平平稳性的折中，仍需在 DAW 中人工试听。

## 0.99.20

为 BANDWIDTH 增加基础宽度说明：Even Coverage 的 Input / Direct 合成频段使用双倍基础宽度，输入检测器仍使用基础宽度；其他声源按基础宽度工作。44.1、48、96 kHz 的 24 段 Direct 定点测试均通过，并将两段人声及鼓组加入 Direct 默认设置的离线电平和峰值检查。新增同样三种采样率下的 24→48 段宿主自动化电平过渡回归测试。DAW 内人工试听仍未完成。

## 0.99.19

修正 Even Coverage 在内部载波模式下削弱短 Release 频谱跟随的问题。Direct 保留加宽的合成频段，分析器维持原有选择性；Internal Auto、MIDI 和侧链使用 Detailed 的窄频段响应。频段布局视图随声源显示实际有效宽度。使用两段人声与鼓组素材复测短 Release 频段相关性和动态起伏，均通过既有阈值。Direct 24 段、4.5 kHz 的处理器级测试中，Even Coverage 输出 RMS 约 0.062，仍超过 Detailed 的 4 倍。离线 Direct 默认设置验收现覆盖 Pad、Pluck、贝斯、两段人声和鼓组，并检查相对电平变化及输出峰值；这些测量不能代替 DAW 内的人工试听。

## 0.99.18

中央视图增加 Vocoder band layout：按当前频段数、FILTER DETAIL、BANDWIDTH 和逐频段宽度绘制标称频段覆盖。声码器工作时可直接检查频段布局，避免误把演化滤波器模型当作声码器响应。新增界面截图测试；渲染和文字处理均在界面线程执行。

## 0.99.17

新增 Even Coverage 并设为新实例默认的 FILTER DETAIL 模式。它改善默认 24 段及高频段数时的窄频陷落；从 0.99.19 起，加宽处理仅在 Input / Direct 的合成频段生效。BANDWIDTH 仍可调，较宽设置沿用平滑增益补偿。0.99.17 的处理器级合成单音测试中，24 段、4.5 kHz 的 Direct 输出 RMS 从约 0.012 提升至约 0.094（输入峰值 0.2）；0.99.19 分离分析与合成宽度后约为 0.062。前三种模式的索引及保存状态不变，已有工程保持原选择。

## 0.99.16

修正 Full Coverage 与较高 BANDWIDTH 叠加时，内部 Auto 载波可能产生过高峰值的问题。重叠超过基础覆盖宽度后，对湿声做随滤波器宽度平滑变化的增益补偿；频段数切换时旧频段组保持自己的补偿值。合成单音测试中，8 段、最大 BANDWIDTH 的 Auto 稳定段峰值从 1.47 降至 0.60；12 段降至 0.74。补偿不代替输出电平控制或限幅。

## 0.99.15

新增 FILTER DETAIL 的 Full Coverage 模式，并作为新实例默认值。在 8–23 段按频段数量逐步增加滤波器重叠，24–48 段与 Detailed 使用同一响应。旧工程保存的 Broad / Detailed 选择保持原声音；工厂预设继续使用 Detailed。12 段 Direct、250 Hz 合成测试音的稳定段 RMS 从旧 Detailed 的约 0.002 提升至 Full Coverage 的约 0.099；这只是单频点测试，仍需在 DAW 中试听复杂素材及注意输出峰值。

## 0.99.14

修复新实例从内部载波或其他声源返回 Input / Direct 时，LOW KEEP 自动极性可能依据停用期间的湿声选错方向，造成短暂低频掉落。LOW KEEP 关闭期间不再积累极性证据，旧湿声滤波历史平滑衰减；待 Direct 载波和演化淡入完成后再启用，避免旧噪声复活。旧工程在其他声源模式明确使用 LOW KEEP 时仍维持其路由。

## 0.99.13

新建 Direct 实例默认显示 LOW / OUTPUT 页，让已启用的 LOW KEEP、自动极性、DIRECT DYN 和 STABILIZE 在首次打开时可见。更新 LOW 页入口说明，并增加界面截图与可见性自动检查。声码器 DSP 与 0.99.12 相同。

## 0.99.12

LOW KEEP 自动极性现在把 STABILIZE 和动态补偿产生的湿声增益计入干湿混合后的方向判断。修复较高湿声增益与部分混合设置下低中频相消的问题。新增 44.1、48、96 kHz 的低频极性回归测试。

## 0.99.11

Direct 模式的新实例默认开启 120 Hz 低频保留、自动极性、动态控制和保护，以减小贝斯音符的电平起伏。新实例的 LOW KEEP 仅在 Input / Direct 生效，避免输入低频掩盖内部声源或 MIDI 音符；旧工程继续保留先前在其他声源模式中的 LOW KEEP 路由。LOW KEEP 自动极性现在根据实际干湿混合判断方向，修复 50% 混合时部分低音被抵消的问题。旧工程保存的参数和缺少这些参数的旧状态继续按原设置恢复。

## 0.99.10

The interface now states which sound supplies the modulator and carrier in Auto, MIDI, Direct, and Fusion modes. The detector tooltip explains Peak and RMS behavior, including the short-release bass treatment. Audio processing is unchanged from 0.99.9.

## 0.99.9

For short Release settings, RMS detection now responds faster to rising energy above the bass range while retaining its slower decay. This improves fast spectral handoffs on speech, drums and plucks without changing the default Peak detector or the 80 ms RMS behavior.

## 0.99.8

New Fast Carrier factory preset provides an input-driven, internal-saw vocoder with Peak detection and 15 ms Release. It uses neutral evolution settings so the measured band transfer is easy to hear. Existing factory presets and recalled project settings are unchanged.

## 0.99.7

The Release control now indicates when short-release balancing is active for an internal carrier. Its tooltip explains the tradeoff between faster band tracking and level movement, and distinguishes the short-term balance from the slower STABILIZE control. Audio processing remains the same as 0.99.6.

## 0.99.6

Internal Auto and MIDI carriers now apply a limited, input-relative output balance when Release is below 40 ms. It reduces excess short-term peaks without slowing individual vocoder band envelopes. The effect fades out by 40 ms; Direct and 80 ms default behavior are unchanged.

## 0.99.5

Recalled wet width, unvoiced detail, and analysis conditioning now apply from the first sample after prepare. Parameter automation still uses smoothing.

## 0.99.4

The first attack now uses the recalled transient amount, cutoff, sensitivity and release immediately. Later automation still ramps smoothly.

## 0.99.3

Idle MIDI voices reused by a different channel now start with its own mod-wheel unison mix. Held notes retain smooth wheel response.

## 0.99.2

An idle MIDI voice reused by another channel starts with the new channel pitch bend and pressure. Existing sounding voices retain their smoothing.

## 0.99.1

Held MIDI notes now survive linear host tempo ramps when sample positions are continuous. Playback stops and timeline seeks still release notes.

## 0.99.0

When all eight MIDI voices are occupied, a new note now reuses a pedal-sustained, released key before interrupting a key you are still holding. Covers sustain and sostenuto.

## 0.98.0

Opening the editor with no active spectrum viewer now discards pre-open input frames so stopped playback is not shown as a live spectrum.

## 0.97.0

Corrected the first stereo sample in AA soft clipping after mono playback. Offline Evolution-to-Direct comparisons now select the Direct source at the midpoint; UI captures replace the old image.

## 0.96.0 Evolution 声道切换

- 单声道转为立体声时同步新增右声道的 Evolution 滤波历史，减少居中信号的短暂偏移。
- 三个采样率下覆盖当前滤波算法及 0.2.0 旧工程兼容路径。

## 0.95.0 声码器声道切换

- 不重新准备处理器而从单声道转为立体声时，用单声道历史初始化新增右声道的声码器频段和载波整形状态，减少居中声音短暂偏移。
- 测试覆盖 Direct、内部自动声源、MIDI、采样保持及环形调制；Unison 的立体声宽度在切换后仍能展开。

## 0.94.0 单声道频段图

- 单声道时频段包络图只读取活动声道，避免显示此前停用的右声道历史；切回立体声后重新包含右声道。
- 修复仅涉及显示数据，不改变声码器信号路径。

## 0.93.0 LOW KEEP 声道切换

- 不重新准备处理器而从单声道转为立体声时，新右声道继承单声道的低频滤波历史，减少居中低频短暂偏移。旧右声道的自动极性证据仍会清除。
- 在三个采样率下测试手动及自动极性，同时保留静音时不复活旧证据的回归测试。

## 0.92.0 LOW AUTO 状态提示

- LOW AUTO 已选择但 LOW KEEP 为零时显示 AUTO: SET，区别于启用后等待足够输入的 AUTO: WAIT；工具提示说明各状态。

## 0.91.0 分析滤波的声道切换

- 不重新准备处理器而从单声道转为立体声时，用单声道滤波历史初始化右侧分析高低通，避免分析监听或声码器分析产生短暂的左右不一致。
- 宿主测试覆盖三个采样率、高通与低通，以及立体声到单声道再返回立体声的情形。

## 0.90.0 声源切换时的分析滤波

- Evolution 模式下继续跟踪分析高低通等输入调节状态，减少切回声码器时的分析滤波偏差。
- 增加三个采样率下的宿主级分析监听对照，并提供离线素材切换渲染工具；持续跟踪会在 Evolution 模式下增加运算。

## 0.89.0 声道布局与检测状态

- 不重新准备处理器而从单声道转为立体声时，使用单声道历史初始化新增右声道的瞬态和高频细节检测，避免旧检测状态造成短暂声像偏移。
- 常规立体声继续独立检测；新增三个采样率下的单/立体声切换测试。

## 0.88.0 声源切换时的瞬态检测

- Evolution 模式下继续跟踪输入的瞬态与高频细节，减少切回声码器时因检测状态停滞产生的虚假起音。
- 宿主级测试覆盖持续信号和切换时的真实起音；额外跟踪会在 Evolution 模式下带来少量运算。

## 0.87.0 MIDI 边界防护

- 忽略范围外的 Note Off 音符编号，防止异常输入干扰其他通道的音符计数。
- 增加声源切换、抢占后同音重弹与延音踏板组合的回归测试。

## 0.86.0 声部抢占与 MIDI 事件配对

按 MIDI 通道与音高跟踪重叠事件，即使声部被抢占，旧音符迟到的 Note Off 也不会截断随后重弹的同音。运输状态重置和 All Sounds Off 会清除对应配对状态。

## 0.85.0 重叠同音符释放

同一 MIDI 通道和音高的重叠 Note On 会跟踪配对数量：前一个 Note Off 不再提前结束后一个音符，最后一个 Note Off 才释放；延音踏板和 All Sounds Off 仍按其状态工作。相同音高仍共享一个内部声部。

## 0.84.0 Direct 低频增益平滑

STAB+ 页面新增 DYN SMOOTH，默认关闭。它为 DIRECT DYN 的输入电平检测增加可调平滑，以减少极低频持续音的增益摆动；响应变慢，某些起音的峰值可能升高，可配合 DYN GUARD 并观察输出电平。它不是限幅器，旧工程缺少此参数时保持原行为。

## 0.83.0 强瞬态电平提示

根据强 Pluck 的离线测试，补充 TRANSIENT、DIRECT DYN 与 DYN GUARD 同时使用时的输出峰值提示，以及 OUTPUT / SOFT CLIP 的操作路径。音频算法不变。

## 0.82.0 动态保护待命

DYN GUARD 在其他声源下保持检测器待命，但不作用于其输出；切回 Direct 时可更早响应首个强瞬态。非 Direct 声源的音频保持原有路径。

## 0.81.0 动态保护动作指示

DYN GUARD 最近实际降低 Direct 动态补偿增益时，STAB+ 页面显示 GUARD CUT；指示短暂保持后衰减。它表示内部增益动作，即使湿声被 MIX 静音也可能显示，并不表示输出限幅。

## 0.80.0 单声道与立体声切换

修复声道布局变化后，闲置右声道的旧历史可能在静音时误导 LOW AUTO 的问题；布局切换时清理右声道历史，正常固定布局不受影响。

## 0.79.0 Direct 动态声源交接

切换声源时，DIRECT DYN / DYN GUARD 的增益随实际 Direct 载波平滑交接，避免残留到内部载波。稳定的 Direct 设置保持原有处理。

## 0.78.0 Direct 突发增益保护

STAB+ 页面新增 DYN GUARD，默认关闭。它在 DIRECT DYN 已启用时，对突然出现的强输入快速降低动态补偿增益；左右声道关联，响应及释放经过平滑。它会改变强起音和电平，可能影响音色，不是输出限幅器；用 0 关闭并恢复原行为。STAB+ 按钮显示 GUARD 表示启用，G SET 表示已设置但当前 Direct 动态未生效。

## 0.77.0 自动极性稳定性

LOW AUTO 在两种极性效果接近时保持已有方向，减少低频相位抖动和意外衰减；明显相消时仍可切换。此修复会改变已启用 LOW AUTO 的边界情况，手动极性不受影响。

## 0.76.0 自动极性状态

LOW AUTO 开启时，界面显示 AUTO: WAIT、MOVING、NORMAL 或 INVERT，反映最近一次音频处理的选择；静音时保持已有选择。状态通过原子值从音频线程传递，音频算法不变。

## 0.75.0 自动低频极性与瞬态编辑

LOW 页面新增 LOW AUTO，默认 Off。Auto 使用左右关联、平滑的输入低频与湿声相关性，在正相和反相之间选择较少整体相消的方向；静音或极低电平时保持当前方向。它不是逐频段相位校正，切换时可能改变音色和电平，不保证各频率始终最佳；Off 恢复手动 LOW POLARITY。旧工程保持 Off。

LOW 页面也可直接调整 TRANSIENT，与 ANALYSIS / DETAIL 的 TRANSIENT 是同一个宿主参数；它会影响所有支持瞬态层的声源，并非 Direct 专属。DIRECT DYN 音频算法保持不变。

## 0.74.0 动态与极性状态

LOW 页面关闭时，按钮显示 LOW、INV、DYN 的启用状态；SET 表示 Direct 动态设置已保存但因当前声源不是 Direct 而未生效。非 Direct 模式下 DIRECT DYN 控件显示为不可调，切回 Direct 后恢复设置。音频算法与参数保持不变。

## 0.73.0 Direct 动态与低频极性

LOW 页面新增 DIRECT DYN：仅在 Input / Direct 处理中按左右关联的输入电平进行快速、有界的动态校正，范围为 0–100%；0 保持旧版行为。它可以改善稳态强弱比例，但具有响应时间、可能放大安静段噪声与峰值，并会影响瞬态和其他湿声层，不是限幅器。

LOW POLARITY 可将保留的输入低频反相，帮助处理某些素材的低中频相消。Normal 和 Inverted 的结果依赖素材，反相也可能使其他频率更弱；请对照试听。两个新参数默认关闭或 Normal，旧工程加载时保持原处理。

## 0.72.0 瞬态编辑布局

DETAIL 页面同时显示 TRANSIENT 数量和它的 HP、灵敏度、窗口参数；ANALYSIS 页面仍可调整同一个 TRANSIENT 参数。

## 0.71.0 Pluck 瞬态操作提示

为 TRANSIENT、TRANSIENT HP 和 TRANSIENT SENS 增加起音调整说明，并在使用指南中给出操作路径。音频算法和现有参数保持不变。

## 0.70.0 Direct 动态说明

补充 Direct 模式强弱响应与 STABILIZE 的说明，并加入稳态动态回归测试。音频算法和现有参数保持不变；稳定控制有响应时间，不是限幅器。

## 0.69.0 低频保留提示

LOW KEEP 和 LOW FREQ 的悬停说明明确提醒：频段混合可能导致低中频相消，可通过调整截止频率或保留量试听。音频算法和已有参数保持不变。

## 0.68.0 提示修正与自动化验证

SOURCE MODE 的 Off 提示明确指出可选的 MOD PASS 仍可加入；COLOR 自动化增加 44.1、48、96 kHz 双向及稳定状态回归测试。

## 0.67.0 悬停说明

修复插件编辑器缺少提示窗口的问题；鼠标悬停后可查看参数说明。SOURCE MODE、FUSION MODE、CARRIER > VOCODE 和 AUTO MIDI NOTE 增加了信号流说明。

## 0.66.0 界面放大

窗口可以等比例缩放至默认尺寸的 150%，方便在高分辨率屏幕上阅读和编辑；默认尺寸保持不变。

## 0.65.0 复音声部替换

内部 MIDI 载波复用仍在发声的声部时，频率以约 5 ms 时间常数过渡，减少跨音域替换时的突变；空闲声部仍直接从目标音高开始。

## 0.64.0 自动化平滑

CARRIER > VOCODE、Vocode/Fusion 模式和 COLOR 改变时使用约 5 ms 时间常数平滑，减少自动化产生的瞬态；已保存的静态参数保持兼容。

## 0.63.0 Wide Pad 预设响度

Wide Pad 预设的 MAX BOOST 提高至 8×，以改善处理后较安静的 Pad 素材；稳定强度与 -6 dB 输出设置保留。较高补偿也可能放大噪声和峰值，请根据素材调整。已有工程的已保存参数不会因预设更新而改变。

## 0.62.0 低频保留状态提示

LOW KEEP 启用时，即使 LOW 页面关闭，按钮也显示 LOW ON，提醒主输入低频正在参与湿声。

## 0.61.0 Bass Anchor 预设

FACTORY 菜单新增 Bass Anchor，以 Direct 模式、轻度演化和 LOW KEEP 为低频素材提供一个无需 MIDI 的起点。此预设仍需结合素材试听并调整电平。

## 0.60.0 低频保留

右下角 LOW 页面提供 LOW KEEP 和 LOW FREQ (Hz)。LOW KEEP 使用平滑的互补混合，将主输入的低频逐步带回湿声；LOW FREQ 设置柔和的一阶低通截止频率。默认关闭，旧工程保持原声。该功能会引入主输入低频，即使 MIDI 载波没有音符也可能发声；混合处可能发生明显相位相消，某些低中频音符反而会变轻；可边听边调整 LOW FREQ 或降低 LOW KEEP。低频保留位于 WET WIDTH 之后，因此保留部分使用主输入的立体声分布；MIX、STABILIZE 和 OUTPUT 仍作用于结果。

## 0.59.0 调制直通路由切换

在侧链作为调制源与其他声源之间切换时，调制输入持续平滑过渡，避免 MOD PASS 因输入角色跳变产生尖峰。Direct 模式首次处理不受已保存的侧链角色影响。

## 0.58.0 分析监听切换

声源切换时，Analysis 监听输出跟随短暂淡出与淡入，避免侧链调制源和主输入之间的监听信号突变。声码器自身的分析输入不受此监听淡化影响。

## 0.57.0 侧链角色切换修正

侧链作为调制源时切换到其他载波，输入与载波路由跟随正在淡出的声源，减少角色提前切换引起的突变。切换回侧链也经过平滑过渡。

## 0.56.0 声码器载波切换

在 Input / Direct、内部自动声源、内部 MIDI 声源和侧链载波之间切换时，载波相关输出约用 5 ms 淡出、切换，再用 5 ms 淡入，以减少突变。过渡期间会有短暂电平回落；MOD PASS 不随这一过渡静音。MIDI 松键在过渡期间继续处理。

## 0.55.0 演化与声码器路径切换

SOURCE MODE 在 Off（单路演化）与可用声码器路径之间切换时，两个处理路径短暂并行并在约 20 ms 内交叉淡化，减少切换突变。首次处理使用当时已恢复的设置；静态模式的原有处理保持不变。不同载波之间的切换也具有短暂防突变过渡，仍需要实际 DAW 听感检查。

## 0.54.0 响度补偿上限提示

启用 STABILIZE 时，如果估算所需的向上补偿达到 MAX BOOST 上限，界面显示 STAB MAX。可以在 STAB+ 页面选择更高的 MAX BOOST；增益会同时放大噪声和峰值，STABILIZE 不是限幅器。该提示不改变音频处理。

## 0.53.0 立体声输入频谱

输入频谱分别分析左右声道，并在每个频率显示较高的声道电平（L-R MAX dBFS），避免左右反相信号相消而误显示静音。单声道输入正常显示；这只改变可视化，不改变音频输出。

## 0.52.0 多编辑器频谱切换

同一插件实例打开多个编辑器时，隐藏的频谱页会释放数据使用权，供另一个可见频谱页使用。多个频谱页同时可见时，仍由一个页面读取数据，其他页面会显示提示。

## 0.51.0 声码器控制值保护

声码器包络时间、共振峰偏移和内部演化控制遇到非有限值时使用默认或中性值，避免污染滤波器与包络状态。正常范围内的控制行为保持不变。

## 0.50.0 载波频段频移边界

载波频段上移接近采样率上限时，频段会平滑淡出，避免多个滤波器被压到同一频率而造成高频堆积。未频移的正常频段保持原有声音；已有工程若使用了较大的上移，高频边缘会比之前更弱，实际范围取决于采样率。

## 0.49.0 未启用的频段编辑点

MAP POINT 选择器对当前数量以外的点显示 “(off)”。这些点可以继续编辑和保存，增加 MAP POINTS 数量后会重新生效。

## 0.48.0 立体声包络关联

立体声关联时，左右声道现在读取同一时间点的对侧包络，消除左右处理先后造成的瞬态不对称；频段数量切换时也保持一致。关联为零的原有处理不变。

## 0.47.0 侧链活动提示

侧链检测到短暂信号后，状态提示在界面收到事件后保持约 0.5 秒，避免鼓点等短信号在刷新前被遗漏。该提示只反映最近的信号活动，无法判断静音侧链是否已经路由。

## 0.46.0 MIDI 声部分配

八个声部都在使用时，新音符优先复用已松开、且电平最低的释放声部；所有声部都仍被按住或被踏板保持时，继续使用最早声部。复用释放声部仍会终止该声部的剩余尾音。

## 0.45.0 宿主停止与跳转的 MIDI 尾音

宿主停止播放或跳转时，内部 MIDI 载波会释放现有声部并解除延音与持音踏板锁定，再按 MIDI RELEASE 设置衰减。正常宿主循环保留持有的音符；宿主停止后仍可实时演奏。尾音需要宿主继续提供音频处理回调。

## 0.44.0 检测模式平滑切换

Peak 与 RMS 检测器切换时，调制源和载波的检测值以约 5 ms 时间常数平滑过渡，减少实时切换及自动化造成的包络突变。静态模式的原有行为保持不变。

## 0.43.0 包络保持切换修正

缩短 HOLD 或从 Peak 切换至 RMS 时，不再继续沿用此前较长的峰值保持计数；RMS 本身仍按 HOLD 设置调整其平滑时间。冻结包络时保持原有冻结行为。

## 0.42.0 软削波抗混叠

STAB+ > CLIP MODE 可在 Standard 与 Anti-alias 之间选择。Anti-alias 使用一阶反导数抗混叠来降低削波产生的高频折叠；它会略微改变高频幅度和相位，不能消除所有混叠，也不是过采样或真峰限幅。模式切换平滑，软削波关闭时无声音影响。

此方法不使用整数采样的前瞻缓冲，插件仍报告 0 样本延迟；其时间平均会带来约半个采样的频率相关相位变化。旧工程默认 Standard，保持原有声音。

## 0.41.0 输出软削波

STAB+ 页面新增独立的 SOFT CLIP 和 CLIP CEIL dB。软削波位于整体 MIX 和 OUTPUT 之后；强度为 0 时关闭，100% 时在参数过渡完成后将采样值限制在所设幅度内。宿主旁通仍直接输出主输入。

这是可选的波形饱和处理，与 STABILIZE 的响度补偿分开；部分混合不会保证采样上限，也不保证真峰或编码后的峰值。处理不做过采样，强削波可能产生混叠。旧工程默认关闭。

## 0.40.0 演化滤波器稳定性

旧版与新版演化滤波器现在会在内部处理前隔离非有限值，并限制异常大的有限输入，防止滤波状态被污染后持续输出异常。正常音频电平和原有参数保持不变；此处理不是输出限幅器。

## 0.39.0 载波噪声平滑

NOISE 强度变化增加约 5 ms 的平滑过渡，减少启用和关闭时的突变。切换到演化回退路径期间，内部噪声增益会逐渐清零，避免返回声码器后重新出现旧噪声。开启噪声的旧工程在播放开始时也会有短暂淡入。

## 0.38.0 响度稳定设置

点击 EVOLUTION / OUTPUT 标题旁的 STAB+，可设置 STABILIZE 的最大向上补偿和响应速度。MAX BOOST 可选 2×、4×、8×；STAB RESPONSE 可选 Fast、Normal、Slow，调节增益变化速度。默认 2× 和 Normal 与旧版本一致。

这项处理不是限幅器，较高补偿可能放大底噪和峰值；STABILIZE 的强度与 OUTPUT 仍可在该页面调整。

## 0.37.0 载波频段偏移

在 CARRIER > SHAPE 中调整 CARR GRID st（-12 至 +12 半音），可移动载波合成滤波器的中心频率。调制分析频段保持原位，载波的振荡器音高也不会被此控制改变。数值为 0 时保持旧版本行为。

频段试听按偏移后的载波频率定位；参数平滑变化并支持宿主自动化和工程保存。图中包络柱对应名义频段索引，不是偏移后滤波器的实时频谱；偏移非零时图例会显示设置。频率在接近采样率边界时被限制在安全范围内。

## 0.36.0 波形过渡与曲线复位

内部 Auto / MIDI 载波切换波形时，旧波形和新波形继续实时发声并在约 5 ms 内交叉过渡，避免用固定采样值过渡造成的短时停滞。连续快速切换时，当前过渡完成后使用最新选择；不切换波形时保持原有处理路径。

频段图现在支持双击任意曲线点，将该点复位到对应参数的默认值；其他点不受影响。Shift 拖动与 Shift 双击仍用于频段试听。

## 0.35.0 输入频谱分辨率

输入频谱使用 4096 样本 Hann 窗，在 48 kHz 时频点间隔约 11.7 Hz，有助于观察低频音高；窗口跨度约 85 ms，因此显示对快速变化会有一定时间平滑。频谱隐藏时仍接收输入样本，但不执行 FFT；这只改变界面分析，不增加插件音频延迟。

## 0.34.0 峰值显示

输入与输出电平表保留短暂峰值并逐渐回落；达到或超过 0 dBFS 的采样峰值事件会独立记录，界面刷新后以红色保持约一秒。该读数是采样峰值，不是过采样真峰测量，也不会限制输出电平。

频段试听线改为绿色，以区别 Gate Offset 曲线的紫色门限。

## 0.33.0 图形频段试听

在频段图上按住 Shift 点击或拖动，可直接选择试听频率；按住 Shift 双击可关闭频段试听。普通拖动仍编辑当前参数曲线；图形操作会向宿主发送参数手势。

## 0.32.0 A/B 对比

点击顶部 A/B 按钮切换两组临时参数。第一次切换会将当前声音复制到 B；在 B 中调整后切回 A，再次切换可以恢复 B。切换会通知宿主，自动化可能继续覆盖参数。

两个快照仅保存在当前插件编辑器中，关闭编辑器后清除；工程保存的是当前听到的参数，不保存另一组快照。

## 0.31.0 载波塑形

打开 CARRIER，点击 SHAPE，可调整声码器频段滤波之前的载波：

- DRIVE：渐变加入饱和。
- FOLD：渐变加入波形折叠。
- BITCRUSH：降低幅度精度。
- DOWNSAMPLE：渐变加入采样保持效果。
- RING MIX / RING Hz：环形调制强度与频率。

这些处理适用于内部、侧链和 Direct 载波；在 Direct 中开启它们会改变原音质感，环形调制还会产生新的频率。所有强度默认为零，旧工程维持原声。高强度数字处理有意允许混叠，不是过采样或限幅器；载波监听可用于检查塑形后的声音。

## 0.30.0 宿主旁通与 MIDI

宿主调用插件旁通处理时，音频保持主输入直通，声码器内部仍处理 MIDI、踏板和播放位置并继续推进释放，减少恢复处理后出现滞留音符的情况。旁通时仍有接近正常处理的 CPU 开销；如果宿主在旁通时不向插件发送 MIDI，插件无法得知丢失的松键事件。

## 0.29.0 频段试听

在 ANALYSIS > DETAIL 调整 BAND SOLO 可试听选定频率附近的声码器频段；OFF 返回 MONITOR 所选信号。频率以 Hz 显示，低于 80 Hz 的非零值按 80 Hz 处理，上限按采样率限制。频率在相邻频段之间平滑混合，启用和关闭也有短暂过渡。

该试听只包含声码器频段输出，不包含 MOD PASS、CARRIER PASS、UNVOICED 或 TRANSIENT；Fusion 模式跟随融合方向。WET MIX 和 OUTPUT 仍生效。选择值随工程保存，旧工程默认为 OFF；顶部状态会提示当前处于频段试听，图中绿色竖线标示目标频率。

## 0.28.0 侧链角色

SOURCE MODE 选择 Sidechain 后，在 ANALYSIS > DETAIL 的 SIDE ROLE 中选择 Carrier 或 Modulator。Carrier 保持原接法：侧链作载波、主输入作调制；Modulator 则让侧链提供调制，主输入提供载波。角色切换约 20 ms 平滑过渡。

分析监听、频段包络及 UNVOICED / TRANSIENT 输入跟随所选调制源。整体干声始终来自主输入；未启用侧链时仍回退到演化路径。旧工程默认 Carrier。

## 0.27.0 快速起点

FACTORY 新增四个参数设置动作：Clear Speech 使用 Direct 处理及高频细节；Auto Robot 用内部自动载波，无需 MIDI；Drum Sparks 侧重快速包络与瞬态；Wide Pad 使用慢包络、立体声包络关联及适度扩宽。

这些动作会重置相关参数和频段曲线，并将监听恢复为 Vocoder；它们是探索起点，不保证所有素材响度一致。尚未完成人工 DAW 听感验收。

## 0.26.0 高频细节

在 ANALYSIS 页面点击 DETAIL，可调整六个参数：

- UNVOICED：把被识别为高频噪声的输入细节加入湿声；0 关闭。
- UNVOICED HP：高频检测与通过信号的分界频率。
- UV THRESHOLD：高频包络相对于宽频包络的判定门限，较低值通过更多高频。
- TRANSIENT HP：原有 TRANSIENT 补充路径的高通频率。
- TRANSIENT ms：瞬态慢速检测时间，较长时起音保留更久。
- TRANSIENT SENS：瞬态强度检测的灵敏度。

UNVOICED 是能量比例近似，不是语音识别：高频合成器或噪声也可能触发。与 TRANSIENT 一样，它直接向湿声加入输入细节，即使没有 MIDI 音符也可能发声；它不经过声码器频段滤波。参数支持自动化与保存。旧工程默认关闭 UNVOICED，瞬态检测默认保持原来的 2000 Hz、80 ms 和灵敏度 6。

### 离线细节对比

构建后可运行 ProcessorTests.exe --detail-compare 输入WAV 输出文件夹，输出原音、Direct、细节、频段偏移、2× / 4× 稳定补偿、内部自动载波（包括 G3）、MIDI 和弦声码器、不同截止频率的低频保留、Bass Anchor 及 Wide Pad 预设对照的 32 位浮点 WAV；除明确标为稳定补偿的文件、recording-direct-stabilized 和 Wide Pad 预设外，处理文件关闭 STABILIZE；除 Bass Anchor 和 Wide Pad 预设外，处理文件关闭演化深度。所有文件均不分别归一化。Tests/make_detail_fixture.py 可生成明确标注为合成的浊音/高频噪声测试素材。测试素材与日志不放在发布压缩包中。

## 0.25.0 信号监听

ANALYSIS 页面新增 MONITOR：Vocoder 是正常湿声，Analysis 监听增益、滤波和 Drive 之后的调制输入，Carrier 监听声码器频段处理之前的载波。监听切换有平滑过渡；WET MIX 和 OUTPUT 仍然生效，监听信号不经过 STABILIZE、TRANSIENT 或 WET WIDTH。

Carrier 监听可在没有主输入时听到内部 Auto 载波，使用 MIDI 载波时仍需音符；选择 Sidechain 需要启用侧链总线。监听模式随工程保存，旧工程默认为 Vocoder。部分宿主可能缓存尾音声明，使用持续发声的载波监听导出时请在宿主中核实。

## 0.24.0 立体声包络关联

ANALYSIS 页面新增 ENV LINK：0 为左右频段分别检测，1 为左右使用其平均调制包络，中间值平滑混合。它作用于正向声码器调制，不改变输入声像或反向 Fusion；单声道无效。旧工程默认 0。

响度追踪对极大有限信号的测量做了有界处理，防止异常输入让内部功率计算永久失效；这不是输出限幅。

## 0.23.0 调制分析与湿声

点击 ENVELOPE / BANDS 区域的 ANALYSIS，可切换到六个控制：

- ANALYSIS dB：调制分析输入增益，-24 至 +24 dB。
- ANALYSIS HP / LP：分析输入的一阶高通及低通，数值为 0 时关闭。
- ANALYSIS DRIVE：分析输入的柔和饱和，影响频段包络的响应，并非输出限幅。
- TRANSIENT：依据输入高频能量的短时变化，向湿声加入短暂输入细节；可在 MIDI 无音符时听到起音，不是精确的辅音识别。
- WET WIDTH：声码器湿声的中侧立体声宽度，0 为单声道、1 为原始宽度、2 为两倍侧声；单声道不生效。

分析处理作用于声码器检测输入（Fusion 反向路径也使用处理后的输入频段），不改变 Direct 的原始载波、独立 MOD PASS 或干声。瞬态与宽度作用于完整声码器湿声，在 Source Off 或侧链未启用的演化回退路径不生效；增宽可能影响单声道兼容与峰值。默认参数中性，旧工程缺失参数时也使用中性值。

## 0.22.0 频谱曲线工具

MAP TOOLS 新增六种操作，均作用于 CURVE 当前选中的曲线和已启用点：

- Mirror low / high：将频率方向左右镜像。
- Soften toward neutral：将每个点朝该参数的默认值收缩一半。
- Exaggerate from neutral：以默认值为中心放大偏移至 1.5 倍，超出范围时截断。
- Humanize gently：对各点加入最多参数全范围 5% 的随机偏移。
- Connect first and last：保留首尾点，以直线连接中间点。
- Flatten to selected point：将所有启用点设为 MAP POINT 当前选中点的值。

这些编辑会通知宿主、参与自动化并随工程保存；未启用的点及其他曲线不受影响。运算基于图上归一化坐标，实际参数值以界面为准；此版本没有新增声码器 DSP 算法。

## 0.21.0 修复

- MIDI 声部在切换声源后继续释放；停止播放或跳转时清理遗留音符。
- 频段数量切换增加平滑过渡，Host Loop 对齐宿主循环时间线。
- 修正单声道主输入配合立体声侧链时的下混，并隔离各 MIDI 通道的控制信息。
- 向宿主报告尾音：普通设置报告最长 100 秒；冻结、持续声源或 MIDI 可能报告无限尾音。部分宿主可能缓存此值，离线导出行为仍需在目标宿主验证。

## 当前限制

- 内部 MIDI 合成器支持八音复音，以及按 MIDI 通道处理的延音和抽选延音踏板；超出八音时优先复用最安静的释放声部，若全都被保持则替换最早的声部。
- 输入频谱是实时显示，滤波响应只表示演化滤波器；它们不是测量或混音
  响度标准工具。
- 声源或波形的快速切换、极端自动化及宿主跳转仍需要实际 DAW 听感检查。
- 当前没有专业限幅器、独立预设文件管理或 macOS 构建。
- 尚未完成 Pad、Pluck、贝斯等素材的人工听感验收及目标市场商标核查。



0.4.0 重做了 vocoder 的分析/合成频段与包络控制，实际声音会与 0.3.x 有差异。
本版参考 Vocodex 公开说明中的信号流与控制概念，未实现其所有功能，也不声称声音等同。



0.4.1：Internal MIDI 支持八音和弦及逐声部 Attack/Release，减少叠奏时的电平跳动。
FREEZE MOD 冻结当前的调制源频段包络，输入停止后仍可用载波继续发声；关闭后恢复跟随输入。
冻结开关随工程保存。带宽、频谱映射及频段演化增益增加平滑过渡。



## 0.5.0 音质与界面

- 主界面为 960×820，可缩小到 864×738。中央大图显示真实调制源包络与演化曲线；
  两种数据使用不同颜色、单位与左右标尺。VIEW 可切换到输入频谱。
- FILTER DETAIL：Broad 使用单级带通，Detailed 使用双级带通以增强频段选择性。
  双级滤波和不同频段数量进行了电平补偿；不是对 Vocodex 的音色复制。
- DETECTOR：Peak 跟随频段峰值；RMS 平滑短时能量，减少持续音的整流波动。
  RMS 模式下 HOLD 调整能量平滑时间，Peak 模式下 HOLD 为保持时间。
- FORMANT（st）：正值将分析到的频谱特征映射到更高的合成频段，负值相反；
  它不改变内部载波的音符。
- NOISE：为载波加入高通噪声，帮助高频调制信息在载波缺少高次谐波时仍能传递。
  设为 0 关闭。完整 Vocode 路径下无输入时不会漏出这部分噪声。
- 已修复缓冲区长度改变自由演化输出的问题。旧状态缺少新参数时，
  恢复为中性偏移、无噪声、Peak 检测及 Broad 滤波。
- 所有日志保存在 logs。build.bat 成功后仅替换 Wave Ember-latest.zip。

build/demos 下有 synthetic-modulator.wav 与 internal-chord-vocoder.wav，
由实际处理链导出，均为合成测试信号，且为方便试听分别做了峰值匹配；
不能用它们判断原始增益变化。尚未完成实际 DAW 的人声或乐器听感验收。



质量检查补充：频段数量的电平补偿以宽频测试信号校准；窄带纯音、极窄带宽和
不同共振峰位置仍可能有明显音量差，不能把宽频测试的约 3 dB 差异视为所有素材的保证。
STABILIZE 为有界的平滑增益补偿，并非限幅器或全信号等响保证。
噪声载波跟随 MIDI 力度和声部包络；Broad/Detailed 切换使用持续更新的滤波状态及平滑过渡。
侧链总线未启用时会回退到单路演化，而不是直接输出干声。


## 0.6.0 输入直接处理

新增 Input / Direct 并设为新实例和工厂动作的默认载波路径。内部 Auto/MIDI
仍可选择：它们使用合成器载波，其音高本来就由自动音符或 MIDI 决定。
已保存工程继续使用原先模式；更新后若仍听到合成器音高，请手动将
SOURCE MODE 选择为 Input / Direct，不会强制改写已有工程。

顶部显示当前信号角色；Input / Direct 下禁用无关的 SOURCE WAVE 和
AUTO MIDI NOTE。Vocode 下 CARRIER > VOCODE 从原始载波渐变到声码器处理，
Fusion 下同一控制显示 FORWARD > REVERSE，避免误以为它是干湿混合。
整体干湿比仍由 MIX 控制。Direct 默认噪声为零，可先用 RMS 检测减小持续音波动。

支持离线渲染本地录音：ProcessorTests.exe 输入WAV路径 输出目录。
录音对比文件保留原始增益，不分别归一化；原声、Direct、Auto 三者均不发送 MIDI。
自动测试检查 44.1/48/96 kHz 下 55/110/220/440 Hz 输入音高保留，
并验证 Direct 输出不受内部自动音符影响。它不代替人工试听与 DAW 验收。

## 0.7.0 输入细节与独立分析带宽

- MOD PASS（0..1）：将高通后的原始输入加到声码器湿声。即使内部 MIDI
  没有音符，打开该项仍有输入直通；默认 0，保持旧工程声音。
- MOD HP（100..12000 Hz）：只影响上述直通路径。两个串联高通段，
  标称截止频率处合计约 -6 dB；不切除调制分析输入的低频。
- MOD WIDTH（0.25..4）：分析滤波器的带宽乘数。较窄时频率选择性更强，
  较宽时包络覆盖更多相邻频率；顶部 BANDWIDTH 仍控制载波滤波器带宽。
  默认 1，独立设置不会改变载波滤波器的中心频率或带宽。
- 增益、截止频率和分析带宽均平滑变化；旧状态缺少新项时恢复为中性值，
  不会继承当前实例上一次编辑的数值。Carrier Breath 工厂动作提供输入细节设置。

参考 Vocodex 的 MOD/HP 与 modulator bandwidth 控制，不声称音色或算法一致。
MOD PASS 是显式高通混音，不是自动辅音识别或噪声轮廓检测。整体 MIX 和
STABILIZE 作用于包含 MOD PASS 的完整湿声；叠加可能改变电平和相位，OUTPUT
仍应按素材调整。Source Off 或未启用侧链时，MOD PASS 仍可独立加入演化回退输出；MOD WIDTH 只影响实际声码器分析路径。

离线录音另导出 recording-direct-detail.wav（RMS、MOD PASS 0.35、HP 3500 Hz、
MOD WIDTH 1.5），与 recording-direct-no-midi.wav 保持原始电平供试听比较。


## 0.8.0 频段增益图

CURVE 选择 Band Gain 后可在图上绘制 12 个映射点（-24 到 +12 dB），
实际声码器频段在点之间插值。0 dB 为中性；增益平滑并随工程保存。
该曲线影响 Vocode 和 Fusion 的频段输出，不影响独立 MOD PASS。
旧工程缺少这些参数时恢复为 0 dB。


0.8.1：Band Gain 模式中，选中点可用 GAIN dB 数值框精调；图中标出 0 dB 参考线，双击点附近将其复位至 0 dB。


0.8.2：RESET CURVE 将当前所选曲线的已启用映射点恢复为中性值；其他曲线及未启用的点保留设置。操作会通知宿主并支持自动化记录。


0.9.0：MOD GATE dB 对每个调制源频段的包络进行阈值减法，降低低电平底噪；-90 dB 为关闭。它会同时降低阈值以上包络，不是自动噪声学习。该控制作用于正向声码器路径，不影响独立 MOD PASS 或 Fusion 的反向路径。旧工程缺失该参数时恢复关闭。


0.10.0：CURVE 选择 Gate Offset 可逐点绘制 -12 至 +12 dB 门限偏移，并在 GATE dB 数值框精调。须先将 MOD GATE dB 调高至 -90 以上；偏移为 0 dB 保持全局门限，支持保存、自动化和 RESET CURVE。旧工程偏移均为 0 dB。


0.10.1：Gate Offset 图中紫色虚线表示全局门限加各点偏移后的目标门限，使用左侧输入包络 dBFS 标尺，低于 -72 dBFS 的部分显示在底边；橙线仍表示右侧偏移值。门限关闭时图中明确提示。虚线是目标值，自动化变化时音频阈值会平滑跟随。


0.11.0：Band Balance 曲线对每个声码器频段的左右声道做平滑平衡（中心不改变电平，左右极限衰减另一侧），单声道时不生效；它不将单侧信号复制到对侧，也不影响 MOD PASS。MAP TOOLS 提供 Smooth active points 和 Flip vertically，针对当前曲线已启用点，保留其他曲线和未启用点。翻转沿图形中线进行；参数支持保存及宿主自动化。


0.12.0：Attack Scale、Release Scale、Hold Scale 分别设置各频段调制包络时间倍率（0.25–4 倍）。Peak 模式 Hold 为保持时间，RMS 模式 Hold 调整能量积分时间。它们影响正向调制源检测；载波包络及反向融合保持原控制。旧工程倍率默认为 1。


0.13.0：Band Width（0.25–4 倍）控制逐频段检测与合成滤波器的带宽；Mod Shift（-12–+12 半音）偏移该频段调制分析位置；Env Saturation（0–1）对门限后的调制包络进行平滑压缩。三者可绘图、自动化和保存；中性值为 1、0、0，旧工程兼容。反向 Fusion 不应用包络饱和。


0.14.0：MAP TOOLS 新增 Copy/Paste、Rotate Left/Right、Randomize Points 和 Quantize to 8 Steps。复制保存在当前编辑器内，关闭编辑器后清除；不同曲线之间按图形归一化位置粘贴，不同点数通过线性插值适配。旋转为循环移动，随机化覆盖当前已启用点的完整范围，量化按归一化坐标分为 8 级。所有修改仅影响当前曲线的已启用点，并通知宿主。


0.15.0：CARRIER BANK 提供 Classic、Warm、Digital 三组内部载波。Warm：Triangle、Soft Saw、Soft Square、Organ；Digital：Pulse 25%、Fifth Harmonics，以及原 Sine、Noise。适用于 Internal Auto 和 Internal MIDI。旧工程默认 Classic；SOURCE WAVE 参数的原有四个编号和自动化保持不变。


0.16.0：顶部 CARRIER 按钮切换内部载波设置：OCTAVE、FINE、GAIN、HP、LP、PHASE。HP/LP 数值为 0 时关闭；相位为右声道相对于左声道的振荡器相位，单声道及噪声波形不产生立体声相位效果。控件只影响内部 Auto/MIDI 载波和其噪声，Input / Direct、侧链与 MOD PASS 不受影响。旧工程各项默认中性。


0.17.0：CARRIER 面板内的 TEXTURE 页新增 UNISON、DETUNE、BLEND、SPREAD、SUB LEVEL 和 SUB OCTAVE。Unison 使用额外失谐声部，Spread 控制左右失谐差；Sub 是低一或两个八度的正弦声部。均仅作用于内部 Auto/MIDI 载波。新旧工程默认 Unison 关闭、Sub 为零。叠加声部会增加 CPU 和电平。


0.18.0：CARRIER > ENV 提供 MIDI 载波的 Attack、Decay、Sustain、Release、Velocity 和 Bend Range。ADSR 控制内部 MIDI 声部及 Unison/Sub；弯音消息按 MIDI 通道影响声部（0.21.0 起），范围以半音计，弯轮信号本身由宿主发送。旧工程缺少新参数时恢复原有声部时间和力度、弯音范围为 0；新实例默认弯音范围为 2 半音。Auto 与 Direct 不使用这些 MIDI 控制。


0.19.0：CARRIER > MIDI MAP 提供 CC64 延音、CC66 抽选延音开关、CC67 柔音深度、调制轮到 Unison、通道触后增益和弯音平滑时间。踏板与表情按 MIDI 通道区分（0.21.0 起）；调制轮需要 Unison 开启。默认踏板和表情映射关闭、弯音平滑 5 ms，旧工程行为保持中性。CC121 重置控制器并释放被踏板保持的已松键声部。


0.20.0：CARRIER 面板底部 CONTOUR / MIX 页提供 CARRIER PASS 与 PASS LP、MOD CONTOUR 与 MOD DEPTH、NOISE CONTOUR 和 NOISE HP。轮廓可选 Input Highs（4 kHz 高通后的输入能量）或 Carrier（加噪前载波包络）；它们是宽频近似，不是自动辅音识别。MOD CONTOUR 作用于已有 MOD PASS；噪声轮廓作用于 NOISE。CARRIER PASS 是独立直通，启用后载波可能在无调制输入时可听到。侧链不可用回退至演化路径时，这些轮廓与载波直通不生效。新参数默认关闭或中性，NOISE HP 默认为原来的 2500 Hz。

## 0.99.69 噪声载波采样率补偿

CARRIER > CONTOUR / MIX 的 NOISE RATE 可补偿内部 Noise 波形在不同采样率下的频谱电平，以 48 kHz 为基准。它不影响其他波形、Sub 或独立的 NOISE 混合。补偿可自动化，切换时平滑过渡；高采样率下原始噪声载波电平可能增加，请留意输出峰值。

新实例和旧工程默认关闭以保留既有声音；重新应用 Noise Veil 工厂预设时开启。44.1、48、96 kHz 的人声和鼓组重采样素材用于自动电平及跟随检查；实际听感和宿主表现仍需人工验收。

## 0.99.70 Direct GUARD 突发瞬态

修复低电平持续底噪使 GUARD 保留过高增益的问题：突发信号显著超过近期峰值时，快速收回残留增益并短暂保持，让较慢的峰值检测接手。安静的持续声音仍可获得提升；GUARD 关闭时该保护不作用于输出。已有工程开启 GUARD 时，这种突发情形的声音会有所变化。GUARD 不是限幅器，不能保证输出峰值不超过 0 dBFS。

0.99.71：调整 CONTOUR / MIX 面板的行距，避免小尺寸界面中 NOISE RATE 与下方按钮边缘重叠。

0.99.72：对 SHAPE 面板应用相同的行距修正，避免 CARR GRID 与底部按钮边缘重叠。

0.99.73：NOISE RATE 仅在内部 Classic / Digital 的 Noise 波形下可操作；切换其他波形时保留设置，并显示为不可用。

0.99.74：修复 VST3 元数据中的重复 Fx 分类；插件标识与参数保持兼容。

0.99.75：新增 Bass Blend 工厂起点。它使用 Direct、50% 湿声、LOW AUTO 和 GUARD；保留一半干声以减少部分贝斯素材的低中频损失，所有参数仍可自由调整。工厂动作会重置参数和频段曲线，可先切换到 B 槽比较。该起点的自动素材测试不能代替实际 DAW 试听。


0.99.76：LOW 页面增加 AUTO MODE，可在 Classic 与 Low Focus 之间选择。Low Focus 在 LOW AUTO 启用时采用更低频的极性调整并更快响应 MIX 变化；不同素材的低中频仍可能改变，需试听比较。默认和旧工程为 Classic，手动极性沿用原算法；模式切换平滑，支持宿主自动化和工程保存。

0.99.77：修正 Low Focus 与载波频段移位组合时可能出现的过度相消。载波频段或共振峰移位不为零时平滑回退到 Classic；两者归零后恢复 Low Focus，LOW 面板显示 MODE: SHIFT。

0.99.78：改善 Low Focus 极性选择，检测可能的严重低频相消；补充半湿切换测试，并在算法交叉淡化时显示 MOVING。

0.99.79：改进 Low Focus 在 MIX 变化时的相消保护，减少旧混合比例的判断延迟。

0.99.80：改进 Low Focus 相消保护，避免高频成分掩盖低频相消。

0.99.81：加强 Low Focus 判断的频段隔离，减少较强高频遮蔽低频相消的情况。

0.99.82：改进 Low Focus 立体声极性保护，减少单侧低频被严重抵消的情况；两侧仍使用共同极性。

0.99.83：改善手动反相切换到 LOW AUTO 时的严重相消保护，检测器等待期间仍可触发保护。

0.99.84：让 Low Focus 在低频相消约 6 dB 时更早评估极性保护。

0.99.85：加快 Low Focus 相消保护对输入相位变化的响应。

0.99.86：修正 LOW AUTO 未启用时错误显示 MODE: SHIFT 的界面提示。

0.99.87：Low Focus 遇到左右声道需要相反极性时，使用共同的折中极性，界面显示 AUTO: BLEND；两侧仍保持关联。

0.99.88：修复立体声冲突消失后，Low Focus 可能停留在 AUTO: BLEND 的问题。


## 0.99.89

修复宿主开启循环但缺少拍点时，向前跳转后 MIDI 声部未释放的问题；修复缺少循环边界时，正常向后回绕误释放持续音的问题。循环信息不完整时，向后位置跳变按回绕保留声部，向前跳变释放旧声部。宿主不提供边界时无法完全区分向后定位与循环回绕。

测试素材移至 Tests/fixtures，构建前校验 SHA-256，不再依赖 build/demos 中的历史文件；试听素材不进入插件压缩包。

## 0.99.90

修复循环开启时越过循环区间继续播放，MIDI 载波持续音被误释放的问题。从区间外向后定位会正常释放旧音符。

## 0.99.91

修复 Direct 模式下 LOW KEEP 的 Low Focus 极性保护。当左右声道偏好的极性相反、其中一侧的低频接近完全相消时，仍能进入 AUTO: BLEND，保留两侧的低频。

## 0.99.92

Direct 模式下，启用 Dynamics Guard 时，低于 30 ms 的 Release 会逐步加入湿声动态补偿，减轻鼓组起音后的音量回弹。新增人声、鼓组和贝斯的 MIX 往返自动化及起音回归测试。

## 0.99.93

Direct 的 LOW KEEP 在 MIX 接近全湿时会提前向全湿极性过渡，减少贝斯和鼓组在反复自动化时的低频下陷。相消保护仍按实际干湿比例判断。

## 0.99.94

Direct 短 Release 的湿声动态补偿更快压住起音后的增益回弹，保留原有的增益恢复速度。补偿强度仍随 Release、Dynamics 和 Guard 设置变化。

## 0.99.95

Direct 的 Low Focus 在 MIX 超过一半后逐步向全湿极性过渡，缓解往返自动化中贝斯的局部低频下陷。

## 0.99.96

Direct 的 Low Focus 从 MIX 40% 起逐步增加湿声对极性判断的权重，减少快速往返自动化时接近全湿的低频下陷。新增三种自动化速度的素材回归，按平滑后的 MIX 计算干湿能量参考。

## 0.99.97

Direct 的 Low Focus 在左右声道的极性冲突接近相消门槛时，会稳定保持 AUTO: BLEND。冲突解除后恢复常规极性选择。

## 0.99.98

Direct 的 Low Focus 会根据 MIX 的移动速度提前向全湿极性过渡，减轻快速自动化时的低频下陷。人声、鼓组和贝斯的素材回归覆盖三种自动化速度和三档 Release。

## 0.99.99

Direct 的 Low Focus 在 MIX 快速移动时会更快完成已经确认的自动极性过渡，减少贝斯在过渡中的短暂低频下陷。

## 0.99.100

Direct 在 Low Focus 生效且 MIX 快速移动时，会适当减弱短 Release 的湿声动态补偿，减轻贝斯在极性过渡后的低频下陷。新增 MIX 上升和下降途中的短 Release 鼓组起音检查。

## 0.99.101

Direct 的 Low Focus 在极快的 MIX 自动化下会提前确认从正常极性到反相的过渡，减轻 5 ms Release 的贝斯低频下陷。回归覆盖 44.1、48、96 kHz 的人声、鼓组和贝斯，以及快速 MIX 上升和下降时的鼓组起音。

## 0.99.102

Direct 的 Low Focus 在 MIX 自动化接近端点、短暂停慢时，会平滑退出快速 MIX 保护，减轻正弦往返中的低频下陷。素材回归涵盖三角和正弦自动化以及三个采样率。

## 0.99.103

Direct 的 Low Focus 在极快的 MIX 往返中更早增加湿声的极性判断权重，减少鼓组接近全湿时的低频下陷。回归新增 0.18 秒正弦自动化途中的 5 ms 鼓组起音检查。

## 0.99.104

Direct 的 Low Focus 在短 Release 且 MIX 快速下降时，会在强起音后适度压低湿声，缓解干声回升时的峰值回弹。

## 0.99.105

Direct 在短 Release 的快速 MIX 下降中，会在干声占比回升后进一步压低短暂叠加的湿声，并在接近干声端时撤掉额外衰减。
