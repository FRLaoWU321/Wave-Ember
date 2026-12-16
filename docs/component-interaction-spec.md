# Wave Ember 控件操作规格

适用于 Wave Ember 0.99.105 的旋钮、滑杆和按钮。现有行为来自插件和当前构建引用的 JUCE 源码。建议规则供后续实现，宿主验证项和验收案例均未执行。频段图只在与这三类控件共享参数时纳入说明。 [CMakeLists.txt:2][build]

## 共用规则表

以下为**建议采用的统一规则**。表中的撤销指插件参数编辑历史的目标行为。当前插件未提供该历史，宿主是否生成及合并撤销记录另行验证。

| 操作 | 触发方式 | 参数何时生效 | 界面反馈 | 取消方式 | 是否计入撤销 |
| --- | --- | --- | --- | --- | --- |
| **R1 连续拖动** | 主键按住旋钮面或滑块并移动。拖动中可按住或松开 Shift | 首个实际变化开始宿主手势，之后实时写入，松手结束手势 | 控件位置和读数同步更新，按住 Shift 时可辨认微调状态 | Esc 结束拖动并回到起点。失去捕获与外部写入的处理见下文 | 一次有效拖动一笔。取消或最终值等于起点时零笔 |
| **R2 点击轨道** | 在滑杆空白轨道按下并在轨道内松开，累计偏移须小于 4 个界面逻辑像素 | 有效松手时写入目标值 | 按住时显示候选位置，滑块和实际读数等到松手才更新 | 移出轨道、偏移达阈值或按 Esc 时取消 | 有变化一笔 |
| **R3 数值编辑** | 单击数值框，或控件有焦点时按 Enter 或 F2 | Enter 提交合法输入。输入期间参数继续接收宿主更新 | 光标初次选中全文，输入错误在框内提示。自动化更新实际值时保留草稿 | Esc、Tab、失焦或控件隐藏时丢弃草稿，显示当时的实际值 | 有变化一笔。取消、无效或未改动的提交零笔 |
| **R4 键盘步进** | 控件有焦点且未编辑文本时，右或上增加，左或下减少。Shift 微调，Home 和 End 分别到下限和上限 | 每一步立即生效。可识别的按住方向键序列共享一个手势 | 控件位置和读数同步更新，焦点有独立描边 | 松键结束。可取消的连续序列按 R1 处理。已经完成的单步通过撤销恢复 | 单步一笔。连续按键序列合并一笔。触到边界无变化时零笔 |
| **R5 参数复位** | 双击旋钮面或滑块，包括滑块当前占用的轨道区域 | 识别为双击后恢复参数声明的默认值 | 显示默认值和位置，保留焦点 | 第二击之前没有写入。复位已生效后通过撤销恢复 | 有变化一笔 |
| **R6 按钮激活** | 主键在按钮内按下，在按钮内松开。获焦时按下并松开 Enter 或 Space | 松开时执行一次。参数开关和写入参数的命令随即生效 | 手按住期间显示按下。参数开关、展开项及互斥项分别显示持续状态 | 移出后在外部松开、失去焦点或按 Esc 时取消。鼠标松手前移回可激活 | 有效参数开关或命令一笔。纯界面状态零笔 |
| **R7 滚轮与焦点** | Tab 和 Shift+Tab 在可见、启用的控件间导航。旋钮和滑杆忽略滚轮调值 | 参数值保持 | 焦点可见。滚轮保留给界面或宿主的滚动行为 | 继续切换焦点 | 零笔 |

## 现有行为

### 旋钮

七个全局旋钮使用同一种 `juce::Slider::RotaryHorizontalVerticalDrag`。数值框可编辑，放在旋钮下方。每个旋钮绑定一个 APVTS 参数，附件负责映射参数范围和双击复位值。项目设置了显示小数位数，并沿用 JUCE 的拖动灵敏度。 [PluginEditor.cpp:111][knob] [juce_ParameterAttachments.cpp:126][sliderAttach]

| 旋钮 | 参数 ID | 范围与步长 | 默认值 | 当前读数 |
| --- | --- | --- | --- | --- |
| VOCODER BANDS | `vocBands` | 8–48，整数 | 24 | 整数 |
| BANDWIDTH | `vocWidth` | 0.5–2 倍，连续 | 1 | 两位小数 |
| ATTACK | `vocAttack` | 0.2–200 ms，0.1 ms | 5 ms | 一位小数 |
| RELEASE | `vocRelease` | 5–1000 ms，0.1 ms | 80 ms | 一位小数 |
| EVOLVE DEPTH | `depth` | 0–1，连续 | 0.25 | 两位小数 |
| EVOLVE RATE | `rate` | 0.01–1 Hz，0.001 Hz | 0.12 Hz | 三位小数 |
| WET MIX | `mix` | 0–1，连续 | 1 | 两位小数 |

参数定义还包括 ATTACK、RELEASE 和 EVOLVE RATE 的非线性映射。读数位数与合法步长分别设置。 [PluginProcessor.cpp:82][globals] [PluginProcessor.cpp:117][vocoder]

### 滑杆

| 变体 | 现有实现 |
| --- | --- |
| 频段编辑区 | 三条横向滑杆，右侧可编辑数值。第一条随曲线选择绑定当前点的 Depth、Gain、Width 等量。选 Motion 或 Rate 曲线时，第一条仍编辑 Depth，第二、三条固定编辑 Motion 和 Rate。切换点或曲线时重建附件。超过当前 MAP POINTS 的点仍可编辑保存值。 [PluginEditor.cpp:129][bandSlider] [PluginEditor.cpp:156][points] [PluginEditor.cpp:451][rebind] |
| 分页参数 | `addOptional` 对非 Choice 参数建立横向滑杆和右侧数值框，包括 LOW KEEP、DIRECT DYN、OUTPUT、SOFT CLIP、AUTO MIDI NOTE、BAND SOLO。整数与浮点共用控件。Choice 参数走下拉框。部分滑杆随声源模式或侧链条件禁用。 [PluginEditor.cpp:270][options] [PluginEditor.cpp:297][optional] [PluginEditor.cpp:524][enable] |
| 同一参数的镜像 | ANALYSIS 与 LOW 页的 TRANSIENT 分别有附件，绑定同一个 `transientMix`。图上的 Shift 试听与 BAND SOLO 滑杆共用 `soloFrequency`。当前编辑器未设纵向、双滑块或范围滑杆。 [PluginEditor.cpp:266][mirror] [PluginEditor.cpp:277][lowMirror] [PluginEditor.cpp:665][visibility] [PluginEditor.cpp:823][solo] |

### 按钮

| 变体 | 控件 | 现有实现 |
| --- | --- | --- |
| 一次性命令 | NEW VARIATION、RESET CURVE | 随机写入 `variation`，或重置所选曲线的活动点。随机可能再次取到当前编号。曲线复位逐参数发送手势。 [PluginEditor.cpp:235][reset] [PluginEditor.cpp:248][variation] |
| 带快照的二选一 | A/B | 一个命令按钮显示当前槽。首次切到 B 复制 A，后续切换捕获当前槽并写回目标槽的差异。快照随编辑器关闭而清空。 [PluginEditor.cpp:95][compare] |
| 宿主参数开关 | FREEZE MOD | `juce::ToggleButton` 绑定布尔参数 `vocFreeze`。用户切换使用一个完整参数手势，宿主写入会更新按钮选中状态。 [PluginEditor.h:126][buttonDecl] [PluginEditor.cpp:233][freeze] [juce_ParameterAttachments.cpp:245][buttonAttach] |
| 界面展开 | CARRIER、ANALYSIS、DETAIL | 展开或收起设置区域。DETAIL 依附 ANALYSIS。状态由编辑器按钮持有。 [PluginEditor.cpp:144][disclosure] [PluginEditor.cpp:641][buttonsVisible] |
| 界面互斥选项 | STAB+ / LOW，CARRIER 的 TEXTURE / ENV / MIDI MAP / CONTOUR / MIX / SHAPE | STAB+ 和 LOW 已手动互斥，均关闭时显示基础区。CARRIER 子页由多个标志及绘制优先顺序决定。同一时刻只显示一页，但可能高亮多个按钮。 [PluginEditor.cpp:135][carrierPages] [PluginEditor.cpp:149][outputPages] [PluginEditor.cpp:665][visibility] |
| 相邻的菜单控件 | FACTORY、MAP TOOLS，以及模式、视图等选择器 | 代码使用 ComboBox。前两者选中一项便执行命令并清掉选中项，FACTORY 另显示上次应用名称。其他选择器保存界面选项或绑定 Choice 参数。 [PluginEditor.cpp:151][pointsStart] [PluginEditor.cpp:162][mapMenu] [PluginEditor.cpp:208][menu] [PluginEditor.cpp:297][optional] |

### 已一致的行为与现存冲突

| 项目 | 现有行为与依据 | 采用统一规则后会改变的操作 |
| --- | --- | --- |
| 拖动起点 | 旋钮按相对位移调整，向右和向上增加，两轴相加。滑杆默认跟随鼠标轨道位置，JUCE 在 mouseDown 就进入拖动处理，所以按轨道可立即跳值，点在滑块上也可能随落点微移。 [juce_Slider.cpp:767][drag] [juce_Slider.cpp:852][mouseDrag] [juce_Slider.cpp:1326][sliderDefaults] | 保留旋钮拖法。滑块抓取不跳值，轨道点击改为松手确认并可撤回。 |
| 微调、滚轮与键盘 | 两类数值控件沿用相同 JUCE 默认交互。Ctrl 或 Alt 可在适用范围触发速度拖动，Shift 没有固定微调倍率。滚轮默认启用。方向键处理要求收到焦点事件并拒绝修饰键，Slider 默认不接受键盘焦点，方向键代码也没有把值更新包进拖动手势。 [juce_Slider.cpp:929][dragMode] [juce_Slider.cpp:1029][sliderKey] [juce_Slider.cpp:1139][wheel] [juce_Slider.cpp:1326][sliderDefaults] [juce_Slider.cpp:1455][sliderFocus] | Shift 统一微调。Tab 可达，方向键和 Home / End 能正常通知宿主，滚轮不再误改值。 |
| 文本入口与提交 | 旋钮和滑杆均可单击数值框进入编辑，Enter 提交，Esc 丢弃。JUCE Label 默认失焦提交。宿主回传引发显示字符串变化时，`Slider::updateText` 会调用 `Label::setText` 并关闭编辑器，草稿可能丢失。参数解析继承 JUCE 数字转换，项目没有统一的格式校验。 [juce_Slider.cpp:445][textUpdate] [juce_Slider.cpp:589][editable] [juce_Label.h:246][labelHeader] [juce_Label.cpp:61][labelSet] [juce_Label.cpp:350][labelClick] [juce_Label.cpp:477][labelEdit] [juce_ParameterAttachments.cpp:126][sliderAttach] | 保留鼠标入口，增加键盘入口。只有 Enter 提交，单位或格式错误就地反馈。自动化不中断编辑。 |
| 复位目标与反馈 | 两类数值附件都把双击设为该参数默认值。全局、频段和分页使用各自的小数位分支。RESET CURVE 是独立命令，作用于活动点。 [PluginEditor.cpp:120][knobFormat] [PluginEditor.cpp:235][reset] [PluginEditor.cpp:309][optionalFormat] [PluginEditor.cpp:463][rebindFormat] [juce_ParameterAttachments.cpp:126][sliderAttach] | 保留双击单值复位及曲线范围。读数按参数单位和步长统一配置。 |
| 按钮按下与激活 | 项目按钮沿用 JUCE 松手触发行为。按下移出后在外松手不触发，拖回可触发。源码提供 Return 激活，项目未为按钮统一增加 Space 激活或重复触发。 [PluginEditor.h:116][buttons] [juce_Button.cpp:470][buttonMouse] [juce_Button.cpp:665][buttonKey] | 保留松手与拖回规则，增加 Space 及可见键盘焦点。命令按钮忽略按键重复。 |
| 页面选中与 DSP 状态 | 先选 ENV 再选 SHAPE 时，ENV 标志仍在。关闭 SHAPE 可以露出 ENV。LOW / STAB+ 的状态后缀也可随 DSP 条件改变，与页是否打开分别计算。 [PluginEditor.cpp:135][carrierPages] [PluginEditor.cpp:489][badges] [PluginEditor.cpp:665][visibility] | CARRIER 子页始终只有一个选中。再次点击当前页返回基本设置。页面选中、参数已开和 DSP 已生效分别反馈。 |
| 选择器与命令菜单 | JUCE ComboBox 获焦后的方向键可直接改变选项。命令菜单在选项变化时直接执行，而项目没有单独的键盘预览和确认。 [PluginEditor.cpp:162][mapMenu] [PluginEditor.cpp:213][factoryMenu] [juce_ComboBox.cpp:455][comboKey] | FACTORY 和 MAP TOOLS 改为先打开菜单，再移动高亮，显式确认才执行。普通选项仍可用方向键选择。 |
| 手势与撤销 | APVTS 的 UndoManager 是 `nullptr`。旋钮和滑杆附件记录鼠标等操作的宿主手势。编辑器命令也逐参数通知宿主。工程存取使用 APVTS 状态，A/B 使用编辑器快照。目前无插件撤销入口或事务栈。 [PluginProcessor.cpp:19][apvts] [PluginProcessor.cpp:654][state] [PluginEditor.cpp:95][compare] [juce_AudioProcessorValueTreeState.cpp:482][attachmentFactory] [juce_ParameterAttachments.h:166][gestureAttachment] | 定义一次操作的边界，连续拖动合成一笔，批量命令归为一笔逻辑事务。宿主撤销和自动化写入由宿主验证矩阵判定。 |

## 建议采用的统一规则

### 旋钮

- **拖动与微调。** 沿用向上和向右增加。按下时记当前位置，输入位移为向右距离加向上距离，250 个逻辑像素走满归一化范围。按住 Shift 时，同样位移产生十分之一的变化。拖动中切换 Shift 以当前值和指针为新起点。保留参数的非线性映射，累计微调位移后再取合法步进。普通单击旋钮面只获取焦点。 [R1](#共用规则表)
- **编辑与复位。** 按 R3 打开、提交和取消数值框，按 R5 双击旋钮面复位。双击数值框继续用于文本选择。按 R4 用方向键步进，按 R7 忽略滚轮。 [共用规则表](#共用规则表)
- **单位与边界。** 标签或读数明确显示 ms、Hz、dB、半音、倍率等单位，编辑时接受裸数或匹配的单位后缀。MIX 和 DEPTH 保持 0–1 比例。接受符号、小数以及有限数字，单位错误、空串和非数字在 Enter 时提示。有限但越界的值先夹到范围内，再吸附到最近的参数合法步长，提交后展示实际值。例如 RELEASE 输入 `4 ms` 得到 `5.0 ms`，输入 `10 Hz` 则保留草稿并显示错误。
- **步长与精度。** 有声明步长时，方向键一步为一个合法步长，Shift 也以一个合法步长为最小单位。连续参数的方向键步长为归一化范围的 1%，Shift 为 0.1%，再由参数映射到读数。到边界后继续向外输入保持边界值。对离散参数，读数应能区分每相邻一步。对连续参数，获焦或调整时提供能区分键盘微步的精度。首次进入编辑时显示足以往返转换的当前值，直接按 Enter 不因显示四舍五入改变参数。

### 滑杆

- **滑块拖动。** 按 R1 从抓取时的值连续调整。按下时保持值，普通拖动保留指针相对滑块的初始偏移。横向左低右高。以后若加入纵向滑杆，规定下低上高。有效轨道全长对应归一化 0–1。Shift 拖动时，同样的距离产生十分之一的变化。切换 Shift 时以当前值和指针重新定位。 [共用规则表 R1](#共用规则表)
- **轨道点击。** 按 R2 在空白轨道松手时跳到松手位置，预览候选值与当前值可区分。轨道上的长拖或拖出轨道取消候选，需要连续扫值时从滑块开始。轨道点击使用绝对位置，Shift 不改变落点。 [共用规则表 R2](#共用规则表)
- **键盘与数值。** 直接沿用共用表 R3–R5、R7 和旋钮的单位及步长规则。每个滑杆的名称及单位来自筛选后的当前参数，不能只给三条频段滑杆共用一个无区分的名称。选择 Point 4 时，应能读出当前滑杆对应 Point 4 的哪个量。 [共用规则表](#共用规则表)
- **镜像、重绑与例外。** 同一 ID 的多个滑杆读取同一实际值，每次交互最多由操作中的实例写入。切换 Point、曲线或页面时，先按宿主绑定规则收尾旧交互，再绑定新目标。未启用的点仍可编辑，界面明确标出其设置当前不影响声音。BAND SOLO 的下限 0 读作 `Off`，文本输入也接受 `Off`。Shift 在频段图上继续用于试听定位，滑杆及旋钮内仍为微调。 [PluginEditor.cpp:156][points] [PluginEditor.cpp:451][rebind] [PluginEditor.cpp:823][solo] [PluginProcessor.cpp:177][soloRange]

### 按钮

| 类型 | 激活结果 | 持续反馈 |
| --- | --- | --- |
| 一次性命令 | NEW VARIATION 选一个与当前不同的合法编号。RESET CURVE 仅将当前曲线的活动点还原到各自的参数默认值。 | 松开后回到就绪状态。通过新编号或曲线位置反馈结果。 |
| 参数开关 | FREEZE MOD 在松开时翻转一次。外部自动化改变开关状态时跟随参数。 | 使用勾选或等价标识明确显示开 / 关。 |
| 展开开关 | CARRIER 和 ANALYSIS 控制各自区域。DETAIL 只在 ANALYSIS 展开时可达。父区域收起并隐藏焦点时，焦点回到父按钮。 | 显示展开 / 收起，允许重新打开父区域时恢复其显式子页。 |
| 互斥页面选项 | CARRIER 五个子页共享一个选中值。再次激活当前子页返回基本设置。STAB+ / LOW 同理，保留首次打开 Direct 且启用 LOW KEEP 时进入 LOW 页的规则。 | 一组最多高亮一项，基础页时两组分别可无高亮项。名称或辅助说明区分页面显示与 DSP 状态。 |
| A/B 快照选择 | 保留一个按钮在 A 和 B 之间切换。首次激活复制并切槽，其后恢复目标槽参数。参数有差异才写入。 | 始终显示当前 A 或 B。首次复制后的每次切换都可撤销，恢复切换前的参数和槽标识。关闭编辑器时保留现有快照生命周期。 |

所有按钮执行 R6。指针或按键按住时显示临时按下反馈，鼠标移出时撤掉按下反馈，松手前移回则恢复。Enter 和 Space 仅在按钮获焦时激活，按住期间只保持反馈，松开后最多执行一次。现有命令均用一次触发，无需定义长按或重复命令。

已选中用勾选、页签标记或槽名称表达，键盘焦点有独立轮廓。禁用时降低强调度，保留选择状态及可辨认的禁用原因，跳过 Tab，忽略鼠标及键盘激活。互斥组可用左/右或上/下在启用项之间移焦，Enter 和 Space 确认，移焦不切换页面。FACTORY 和 MAP TOOLS 为命令菜单，获焦后 Enter 或 Space 打开，方向键只移动菜单高亮，Enter 确认，Esc 关闭。 [共用规则表 R6–R7](#共用规则表)

### 宿主绑定、手势和撤销

1. **连续编辑。** 捕获指针时记实际起点。首个合法且与实际值不同的变更前调用 `beginChangeGesture`，拖动中发送变更，松手时调用一次 `endChangeGesture`。Shift 切换和指针出界不拆分手势。没有发出变更时不建立手势。能可靠收到连按与松键事件的宿主内，方向键重复按同一手势处理。宿主吞掉松键时，每次实际键值变更使用一个完整手势，避免手势悬挂。
2. **离散编辑。** 有效轨道点击、文本提交、复位、单次键盘步进和参数开关均在实际写值前开始手势，写完立即结束。参数未变时跳过宿主手势。RESET CURVE、工厂预设和 MAP TOOLS 变换各以一笔撤销恢复实际改变的内容。A/B 首次复制零笔，之后每次切换一笔，即使只有槽位变化。单纯复制曲线和纯界面选择零笔。切换工厂预设或 A/B 时，结束已写值的拖动和绘制并单独记录，丢弃未提交的草稿和点击。若因宿主自动化冲突跳过一次 A/B 切换的撤销，保留当前槽和声音，并清除切换前的撤销记录。
3. **取消与中断。** Esc 在同一个拖动手势里把值恢复到拖动起点，随后结束手势且不增加插件撤销项。如果拖动期间已收到该参数的外部值，Esc 结束手势并显示最新实际值，避免把宿主写入覆盖为拖动前的值。失去捕获、控件禁用、重绑或编辑器销毁时，结束已开始的手势，保留最后已生效值。若要让文本框或别的参数接手焦点，也须先清理旧交互。宿主在写入模式下已记录的自动化点需要由宿主处理。
4. **文本与自动化。** 打开数值框不开始手势。编辑框显示草稿，指针位置及编辑框旁的实际值继续跟随参数。收到宿主更新时保留输入、选区和焦点。Enter 提交合法且确实编辑过的草稿，相对提交时的实际值判断有无变化，并以该实际值作为撤销前值。Esc、Tab、焦点移走或禁用时丢弃草稿，显示当时最新的实际值，即使它与打开数值框时不同。自动化可在提交后继续变化，编辑器继续跟随宿主。
5. **撤销归属。** 推荐后续实现提供单一的插件参数编辑历史，显式撤销入口仅作用于当前插件实例，不全局接管宿主的 Ctrl+Z。一次连续拖动从起始值到最终值生成一笔，连续回到起点、取消、宿主自动化回传和纯界面变化均不入栈。外部值若已改变一笔记录中的目标参数，避免用过期值覆盖该自动化，界面应说明该笔无法按记录恢复。宿主工程历史和自动化轨道仍由宿主处理，配对手势不能保证宿主会合并多参数命令或移除已记录的点。

实现时为每个可编辑控件保持明确的参数 ID、显示名称、单位和可用条件。参数 ID、取值范围、合法步长、非线性映射及默认值沿用 APVTS 声明，格式化负责显示。辅助技术应能读出控件名称、当前值、启用状态以及开关或选项的选中状态。参数推送引起的界面刷新不回发宿主手势。

## 需要在宿主中验证的行为

在 FL Studio 和另一款 VST3 宿主中各执行一次。记录宿主版本、自动化模式、起止值及可见的撤销项。以下为验收前仍需取得的证据。

| 验证项 | 操作与观察 |
| --- | --- |
| 键盘焦点与快捷键 | 在浮动插件窗逐个 Tab 到旋钮、滑杆和按钮，使用 Enter、F2、Space、方向键、Home / End、Esc。确认插件获焦时能收到所需事件，未获焦时宿主的播放、选择和撤销快捷键照常工作。关闭子页后继续 Tab，焦点应落在可见控件。 |
| 手势闭合与写入模式 | 在宿主可用的读取和写入模式下测试拖动、Shift 切换、轨道点击、方向键按住、双击、菜单命令。检查首个变化前开始、最后变化后结束，关闭编辑器和隐藏控件时也能闭合。若宿主不给松键事件，确认逐步退回完整手势且不会卡在写入状态。 |
| 文本与自动化竞争 | 播放 RELEASE 或 MIX 的自动化，输入草稿后分别按 Esc、Enter、Tab 和点击插件窗外。确认文本草稿的显示与数值更新并存，Enter 只发送一次有效编辑，取消时恢复到取消瞬间的宿主值。另测宿主写入时同一参数与拖动竞争。 |
| 撤销粒度 | 先录一次完整拖动，再运行 RESET CURVE 或切换到已有快照的 A/B。确认插件历史各一笔，另外记录各宿主是否把多参数命令合并，以及 Esc 回滚在宿主自动化轨道留下哪些点。 |
| 条件禁用与共享参数 | 打开 LOW 或 ANALYSIS 后，用宿主改变声源、侧链可用状态或 `transientMix`。检查两处显示同步，切页和变更可用性时手势正确结束，禁用控件不会通过键盘触发。 |

## 验收案例

以下案例针对统一规则，以合法参数初值和控件已启用为前提。

### 旋钮

| 操作 | 预期结果 |
| --- | --- |
| WET MIX 从 0.50 开始向右拖 25 逻辑像素 | 调到 0.60，声音随拖动更新。松手结束一个宿主手势并记一笔。 |
| 从 0.50 按 Shift 向上拖 25 逻辑像素，继续按住鼠标并松开 Shift | 先到 0.51。切换修饰键时读数不跳，继续移动才按普通速度变化。全程只用一个手势。 |
| 拖动中把指针移出旋钮并按 Esc | 没有外部写入时回到拖动起点，立即收尾，无新撤销项。 |
| Tab 到 RELEASE，按 F2 输入 `4 ms` 并按 Enter，再双击旋钮面 | 输入提交为 5.0 ms，而双击恢复到 80.0 ms。两次实际修改各记一笔。 |
| Tab 到 RELEASE 后按右箭头，再按 Home | 先加 0.1 ms，再到 5.0 ms。参数已在下限时按左箭头无新手势。 |
| 进入 RELEASE 输入 `10 Hz` 并按 Enter。宿主在此时把参数更新到 120 ms，再按 Esc | 单位错误，草稿和错误提示保持到 Esc。退出后显示 120.0 ms，没有新宿主手势。 |

### 滑杆

| 操作 | 预期结果 |
| --- | --- |
| 抓住 LOW KEEP 滑块偏右的位置后向左拖 | 按下时不跳值，向左连续减小。松手只生成一笔。 |
| 按住空白轨道到目标点后移出松手，再在目标点重新单击 | 第一次只出现预览且取消。第二次在松手时一次性跳到所选值。 |
| Tab 到 OUTPUT，按右箭头、Shift+左箭头、End | 先加 0.1 dB，再减 0.1 dB，最后到 +12.0 dB。每次变更都显示实际值。 |
| 键盘编辑 Point 2 深度但未提交，打开 Point 3 | Point 2 的草稿被取消，两点都没有被草稿改写，显示 Point 3 的保存值。 |
| 拖动 LOW 页的 TRANSIENT 后切到 ANALYSIS 查看 TRANSIENT | 显示同一参数值。切页和镜像刷新不另写参数或新增撤销项。 |

### 按钮

| 操作 | 预期结果 |
| --- | --- |
| 按住 NEW VARIATION，移出再松手。随后在按钮内正常单击 | 第一次仍为原编号。第二次只换一次，且编号不同。只有第二次计入撤销。 |
| Tab 到 FREEZE MOD，按住 Space，再松开 | 按住时仅有按下反馈，松手后开关翻转一次。按住不产生重复事件，宿主收到一次完整手势。 |
| 点 ENV，再点 SHAPE，再点一次 SHAPE | 先只选 ENV，再只选 SHAPE，最后回到 CARRIER 基础设置。全过程无参数手势。 |
| 将焦点移到当前启用的 LOW，按 Enter 打开，再用方向键移焦到 STAB+ | LOW 页面继续显示。松开 Enter 确认 STAB+ 后才换页，只保留一个选中态。 |
| 聚焦 MAP TOOLS，打开菜单后用方向键高亮 Randomize points，再按 Esc | 菜单关闭，频段值保持，撤销历史无新增。禁用的 Paste curve 在复制前也不能激活。 |
| 让活动点和非活动点都偏离默认值，用键盘激活 RESET CURVE | 只有当前曲线的活动点回到默认值。插件历史只记一笔，撤销恢复这些活动点。 |

[build]: ../CMakeLists.txt#L2
[knob]: ../Source/PluginEditor.cpp#L111
[knobFormat]: ../Source/PluginEditor.cpp#L120
[globals]: ../Source/PluginProcessor.cpp#L82
[vocoder]: ../Source/PluginProcessor.cpp#L117
[bandSlider]: ../Source/PluginEditor.cpp#L129
[pointsStart]: ../Source/PluginEditor.cpp#L151
[points]: ../Source/PluginEditor.cpp#L156
[rebind]: ../Source/PluginEditor.cpp#L451
[rebindFormat]: ../Source/PluginEditor.cpp#L463
[options]: ../Source/PluginEditor.cpp#L270
[optional]: ../Source/PluginEditor.cpp#L297
[optionalFormat]: ../Source/PluginEditor.cpp#L309
[enable]: ../Source/PluginEditor.cpp#L524
[mirror]: ../Source/PluginEditor.cpp#L266
[lowMirror]: ../Source/PluginEditor.cpp#L277
[visibility]: ../Source/PluginEditor.cpp#L665
[solo]: ../Source/PluginEditor.cpp#L823
[soloRange]: ../Source/PluginProcessor.cpp#L177
[reset]: ../Source/PluginEditor.cpp#L235
[variation]: ../Source/PluginEditor.cpp#L248
[compare]: ../Source/PluginEditor.cpp#L95
[buttons]: ../Source/PluginEditor.h#L116
[buttonDecl]: ../Source/PluginEditor.h#L126
[freeze]: ../Source/PluginEditor.cpp#L233
[disclosure]: ../Source/PluginEditor.cpp#L144
[buttonsVisible]: ../Source/PluginEditor.cpp#L641
[carrierPages]: ../Source/PluginEditor.cpp#L135
[outputPages]: ../Source/PluginEditor.cpp#L149
[badges]: ../Source/PluginEditor.cpp#L489
[mapMenu]: ../Source/PluginEditor.cpp#L162
[menu]: ../Source/PluginEditor.cpp#L208
[factoryMenu]: ../Source/PluginEditor.cpp#L213
[apvts]: ../Source/PluginProcessor.cpp#L19
[state]: ../Source/PluginProcessor.cpp#L654
[drag]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L767
[mouseDrag]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L852
[dragMode]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L929
[sliderDefaults]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L1326
[sliderKey]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L1029
[sliderFocus]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L1455
[wheel]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L1139
[textUpdate]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L445
[editable]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Slider.cpp#L589
[labelHeader]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Label.h#L246
[labelSet]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Label.cpp#L61
[labelClick]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Label.cpp#L350
[labelEdit]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_Label.cpp#L477
[buttonMouse]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/buttons/juce_Button.cpp#L470
[buttonKey]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/buttons/juce_Button.cpp#L665
[comboKey]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_gui_basics/widgets/juce_ComboBox.cpp#L455
[sliderAttach]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_audio_processors/utilities/juce_ParameterAttachments.cpp#L126
[buttonAttach]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_audio_processors/utilities/juce_ParameterAttachments.cpp#L245
[gestureAttachment]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_audio_processors/utilities/juce_ParameterAttachments.h#L166
[attachmentFactory]: https://github.com/juce-framework/JUCE/blob/72782788ce18c2d4d760b28e0921d6ffc6431102/modules/juce_audio_processors/utilities/juce_AudioProcessorValueTreeState.cpp#L482
