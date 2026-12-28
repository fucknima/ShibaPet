# 柴犬桌宠 · ShibaPet

用 [Terminus](TERMINUS.md) 的 ANE 内核读写 + SpringBoard RemoteCall，把一只**卡通电波柴犬**
放到 iPhone 主屏幕上：它自己满屏溜达、尾巴摇、会眨眼；点它、双击、长按、滑动都会触发不同的
宠物动作，像以前的 QQ 宠物一样，退出 App 后继续待在桌面上。

**已构建（GitHub Actions，未签名 IPA）**：[ShibaPet-unsigned.ipa](https://github.com/fucknima/ShibaPet/releases/download/shibapet-latest/ShibaPet-unsigned.ipa) · [sha256](https://github.com/fucknima/ShibaPet/releases/download/shibapet-latest/ShibaPet-unsigned.ipa.sha256) · [发布页](https://github.com/fucknima/ShibaPet/releases/tag/shibapet-latest)
（CI 用 Xcode 27.1 编译，IPA 内已确认含 `kernelcache.iPhone19,2-24A446` 与 `shiba-sprites/`；自签后安装。）

> 本仓库是 Terminus 的衍生项目（GPL-3.0，见 `LICENSE.txt`）。内核利用、KASLR、Duo
> RemoteCall 等底层代码来自 Revealer-team/Terminus，未做改动；新增的是 `shiba/` 下的
> 桌面宠物应用、精灵美术、SpringBoard 宠物安装器、kernelcache 打包脚本。

![mugi shiba](shiba/docs/mugi_sheet.png)

![trot](shiba/docs/shiba_trot.gif)

![actions](shiba/docs/actions_sheet.png)

---

## 0. 当前构建状态（v3.1：回复期 bulk 会话 + Mugi 柴犬）

**速度**：参考 `/root/terminus-shiba`（v1.2/v1.3）的做法，在第一个 trap 之后为整个
回复期开一个常驻的 bulk read session（`RCReadSessionBegin(@"reply-bulk")`），让
getpid 预检、overlay RemoteCall、guard/state restore 的每次 `thread_options` 清除都走
`krw_kwrite64_observed`（observed store，立即 unload 确认），而不是带 1.2 秒 H18 settle
的 composed exact 路线。原来每次 dispatch ≈1.6 秒（≈140 次 dispatch 要 5–6 分钟），
改完后整个安装显著缩短。

**美术**：柴犬换成 `/root/terminus-shiba` 项目 git 历史里的 Mugi 柴犬（6 帧走路循环，
`mugi_walk0..5.png`，256×256）。之前 code-drawn 的柴犬确实不像柴犬，已弃用（旧帧仍
留在 `shiba-sprites/` 里但不再进 plist）。

* 柴犬 6 帧走路循环（`UIImageView.animationImages`）；App 端把 18 张 PNG（6 走路 +
  3 组特效 × 4 帧）打成一个二进制 plist (`http://127.0.0.1:PORT/sprites.bplist`) 一次取回；
* 窗口固定在 402×874 屏幕的 (121, 520) 160×160 pt；
* 3 个互动：**单击 → 爱心**、**双击 → 汪!**、**长按 0.45s → Zzz**（各 4 帧，末帧空白）；
* run-loop check-in 按墙钟每 12 秒（或 64 次 dispatch）。

---

## 1. 它是什么

* **应用名**：柴犬桌宠（`ShibaPet.app`，bundle id `com.revealer.shibapet`）
* **目标设备**：iPhone 18 Pro（`iPhone19,2`）· iOS 27.0.1（`24A446`）为主目标；
  同时支持 iPhone Duo（`iPhone19,4`）· iOS 27.1（`24A94425`）。其它机型/版本**直接拒绝**
  （fail closed，见 `shiba/app/shiba_target.m`）。
* **运行方式**：打开 App → 点「把柴犬放到桌面」→ App 依次完成 KASLR 绕过 → ANE 内核读写 →
  找到 SpringBoard 的 Duo RemoteCall 通道 → 在 SpringBoard 里搭出一只 160×160 pt 的
  透明小窗柴犬 → App 退出，柴犬留在主屏幕上。

### 桌面上的柴犬

| 行为 | 触发 | 表现 |
| --- | --- | --- |
| 小跑循环 | 常驻 | 8 帧原地小跑（尾巴摇 / 抖耳 / 眨眼），`UIImageView.animationImages` 无限循环 |
| 满屏巡逻 | 自动 | 9 个随机航点组成的闭合路线，1.8 s 停留 + 1.8 s 移动，`CAKeyframeAnimation` 永久循环（32.4 s 一圈） |
| 摸头 | 单击 | 头顶冒出爱心和星星（`fx_pet`，12 帧一次性播完） |
| 汪汪 | 双击 | 对话气泡「汪!」+ 嘴边喊叫线（`fx_bark`，10 帧） |
| 打盹 | 长按 0.45 s | 飘出 Zzz（`fx_sleep`，12 帧） |
| 蹦跳 | 上滑 | 脚下尘土 + 金色上升箭头（`fx_jump`，8 帧） |
| 小跑 | 左滑 / 右滑 | 对应方向的速度线 + 尘土（`fx_run_l` / `fx_run_r`，各 8 帧） |
| 转圈 | 双指轻点 | 环绕的星星和旋转弧线（`fx_spin`，10 帧） |

所有互动特效都是**一次性帧动画**：末帧全透明，播完自动「隐身」，点多少次都会从头再播。

### 外观

* 赤柴配色（橙 #F3A245 + 奶油 #FFF3DF）、豆眉、白脸颊、黑鼻、ω 嘴、小舌头、粉腮红、
  卷尾（奶油尾尖）、竖耳；
* 320 单位矢量画布 → 480×480 PNG（@3x 显示 160 pt，Retina 清晰）；
* 全部由 `shiba/tools/gen_sprites.py` 参数化生成（`cairosvg`），没有使用任何第三方素材；
* App 图标、预览图、GIF 也由脚本生成（`shiba/tools/make_docs.py`）。

---

## 2. 安装与使用

### 构建

```bash
# 需要 Xcode 27 工具链（与 Terminus 相同）
xcodebuild -project shiba/ShibaPet.xcodeproj -scheme ShibaPet \
  -configuration Release -sdk iphoneos -destination 'generic/platform=iOS' \
  CODE_SIGNING_ALLOWED=NO clean build
```

CI 见 `.github/workflows/build.yml`（校验 kernelcache 的 SHA-256 后编出未签名 IPA）。

### 使用

1. 用你惯用的未签名 IPA 安装方式装到 **iPhone19,2 / 24A446**（或 `iPhone19,4 / 24A94425`）；
2. 打开「柴犬桌宠」，点 **把柴犬放到桌面**；
3. 等进度走完（KASLR → 内核读写 → 连接 SpringBoard → 贴柴犬 1/3 → 2/3 → 3/3）；
4. 成功后 App 自动退到后台，**柴犬就留在主屏幕上**；回到主屏幕即可看到它在溜达、互动。

> 失败时先**重启**再试（日志在 `Documents/ShibaPet.log`，App 内也会显示最近 10 行）。
> 再点一次按钮会先把桌面上的旧柴犬（tag `'SHIB'`）收起再重新放一只，不会叠两只。

---

## 3. 原理：只用 RemoteCall，把柴犬「拼」进 SpringBoard

Terminus 的 Duo RemoteCall 能在 SpringBoard 主线程上发 `objc_msgSend` / 任意 C 函数调用
（`shiba/app/remotecall/shiba_pet_install.inc`，由 `duo_milestone.m` 的 `RCDuoRunOverlay`
调用）。整个宠物**不需要向 SpringBoard 注入任何代码、不创建可执行内存**，只用 SpringBoard
自己的 UIKit 对象：

| 零件 | 做法 | RemoteCall 细节 |
| --- | --- | --- |
| 宠物窗口 | `UIWindow initWithWindowScene:`，160×160 pt，`windowLevel` 1000000，透明、`userInteractionEnabled=YES`，`tag='SHIB'` | 只有巴掌大，窗口之外的主屏幕照常点击 |
| 贴图 | 每帧 480 px PNG 用 `UIImage imageWithData:scale:`（scale 3.0，`difftime` 把 3.0 留在 d0）读入；帧放进 `NSMutableArray` 再 `setAnimationImages:` | App 内起一个 `127.0.0.1` 临时 HTTP 服务（`shiba_run.m` 的 sprite server），SpringBoard 用 `[NSData dataWithContentsOfURL:]` 逐帧取（IP 直连免 ATS）；取不到再退回 bundle 路径 `dataWithContentsOfFile:`。不依赖共享可写目录（`/private/var/tmp` 在 iOS 27 上 App 沙盒不可写） |
| 小跑循环 | `UIImageView startAnimating`，`animationDuration=0.9` | 心跳式循环 |
| 互动 | 7 个 UIKit 手势识别器，`initWithTarget:action:` 的 action 直接指向各特效 `UIImageView` 的 **0 参数** `-startAnimating`；arm64 的 target-action 会多传一个 sender 寄存器，0 参方法正好忽略它 | 单击 / 双击 / 长按 / 上滑 / 左滑 / 右滑 / 双指轻点；`requireGestureRecognizerToFail:` 处理单击与双击竞争 |
| 特效一次性 | 每个特效图层的 `animationRepeatCount=1`，帧序列以**全透明帧**结尾 | 播完自动隐形，下次 `startAnimating` 重新从第 0 帧开始 |
| 巡逻 | `CAKeyframeAnimation`（keyPath `position`）加在 `window.layer` 上：19 个 `NSValue(CGPoint)` 关键点（9 个航点各停 1.8 s、走 1.8 s、回到 P0 闭合成环），`repeatCount=1e9` | `NSValue valueWithBytes:objCType:"{CGPoint=dd}"`；`setDuration:`/`setRepeatCount:` 走 NSInvocation |
| 点击命中区跟随 | UIKit 的 hit-test 用的是 **model layer**，不是 presentation layer。所以安装器用 `NSInvocation` 预排了 20 个 `[window setCenter:航点]` 的 `performSelector:withObject:afterDelay:` 定时器：每 3.6 s 一个，在柴犬走到每个航点的瞬间把 model 中心挪过去 | 覆盖约 **72 秒**的巡逻（2 圈多）；之后视觉继续无限巡逻，命中区停在最后一个航点——**柴犬每次路过那里都还能点**。想刷新覆盖范围，回 App 再点一次按钮即可 |
| 屏幕尺寸 | `[UIScreen mainScreen] valueForKey:@"bounds"]` → `description` → 逐字符 `characterAtIndex:` 读回 | 解析失败回退 393×852（iPhone 17 Pro 尺寸） |

### 安全设计（「不要搞崩手机」）

* **fail closed**：类/图片/消息任何一步失败就中止，窗口在最后一步 `setHidden:NO` 之前
  都是隐藏的；失败日志写 `SHIBA INSTALL FAILED`；
* **不注入代码、不改内核代码段**：只调 SpringBoard 已有 UIKit；所有代码在 App 进程里；
* **只动自己**：安装前按 tag 找到旧柴犬窗口并隐藏/移除，不触碰其它窗口；
* **krw 清理**：沿用 Terminus 的 `krw_deinit`；Duo worker 被隔离（quarantined）时跳过
  内核清理并明确提示重启；
* **KASLR 阶段自动重试**：Terminus 的 slide 投票偶尔会卡在阈值以下（12 票且 2× 第二名；某些启动只拿到 10 票 / 1 个 chain page，而正常启动 2 秒就有 512 chain / 90 票）。`krw_init` 失败并清理后会**在同一启动内再给披露最多 2 次机会**（共 3 次，每次最多 60 秒），不用立刻重启。
* **run-loop 让路**：安装开始先做一次 `CFRunLoopRunInMode` 让路，之后按**墙钟每 2.5 秒**（或每 96 条远程调用）插 1 秒 `CFRunLoopRunInMode`（`RCDuoRemotePhasePause`），
  避免把 SpringBoard 主线程顶到 watchdog（watchdog 是时间问题，不能按调用条数固定节流）；不使用 24A446 上被禁用的 12 秒 nested
  final-commit 循环；
* **定时器数量有界**：20 个一次性 NSInvocation 定时器，随触发逐个释放；
* **重启可恢复**：装不上/半途失败 → 重启 → 再试（与 Terminus Demo 的约定一致）。

### 已知限制（如实写清）

1. 「点击命中区跟随」只预排 20 个事件（约 72 秒，2 圈多巡逻）。之后**视觉**继续无限
   巡逻，但**只有柴犬路过最后一个同步航点时**才能点中。想续期：回 App 再点一次按钮
   （会先收旧柴犬再装新的，几秒钟的事）。
2. 桌面柴犬的「互动」是特效层（爱心 / 气泡 / Zzz / 尘土 / 星星），柴犬本体始终是小跑循环，
   不会因为点击切换成坐、趴等整身姿态（RemoteCall 里没法给 UIKit 塞自定义回调代码）。
3. 柴犬窗口是 160×160 pt 的方块：透明角落也算命中区（点它在「附近」也会触发动作）。
4. 巡逻航点避开状态栏和底部 Home 指示条区域；最上面一排图标与最底下一排图标之间都能走到。
5. 只支持 Duo RemoteCall 的两个精确机型/版本；其它设备在 App 内直接拒绝，不动内核。

---

## 4. kernelcache 打包

`shiba/resources/kernelcache.iPhone19,2-24A446`（23,847,493 字节）已经放进 App bundle 根目录，
Terminus 的 `bundledKernelcachePathForMachine:build:` 会优先用它，**不需要联网**
（`sources/krw/krw.m`）。

| 项 | 值 |
| --- | --- |
| 来源 | Apple IPSW `iPhone19,2_27.0.1_24A446_Restore.ipsw`（11.89 GiB，未整包下载） |
| IPSW 内成员 | `kernelcache.release.v6x-pandia`（ZIP method 8，CRC32 `bcab240e`） |
| 提取方式 | HTTP Range 读 ZIP64 中央目录，只拉这一个成员（`shiba/tools/ipsw_kernelcache.py`） |
| 文件 | IM4P `krnl` + LZFSE `bvx2` 流，解压后 78,315,520 字节 |
| `com.apple.kernel` | UUID `99771081-f0a2-3aa5-a97f-3a3fcee987c3`，vmaddr `0xfffffe000700c000` |
| 校验 | SHA-256 `ce84f1d4f833d8a92a08f82f24f1d89d990d6f380870f08b60627ef45f7f6b33` |
| 与 profile 对照 | `device_profiles/iphone19,2-24a446.json` 的 `static_kernel_base` 同为 `0xfffffe000700c000` |

元数据在同目录 `kernelcache.iPhone19,2-24A446.manifest.json`。重新打包/更新版本：

```bash
# 1) 只拉 kernelcache 成员（不下载整包）
python3 shiba/tools/ipsw_kernelcache.py \
  "https://updates.cdn-apple.com/2026FallFCS/<...>/iPhone19,2_27.0.1_24A446_Restore.ipsw" \
  shiba/resources/kernelcache.iPhone19,2-24A446

# 2) 校验并把 sha256 / uuid / 大小写回 manifest
shiba/tools/package_kernelcache.sh   # 需要 ipsw.me 可访问，使用上面的工具
```

App 启动日志会打印 `bundled kernelcache.iPhone19,2-24A446 found (...)`，CI 会在编译前校验
SHA-256，防止把坏文件打进 IPA。

---

## 5. 目录

```
ShibaPet/
├── README.md / TERMINUS.md / LICENSE.txt
├── sources/ third_party/ resources/ device_profiles/ tests/   # Terminus 原样
└── shiba/
    ├── ShibaPet.xcodeproj/               # 新 App 工程（scheme: ShibaPet）
    ├── app/
    │   ├── shiba_app.swift / shiba_view.swift   # SwiftUI 界面：柴犬预览 + 一键放生 + 日志
    │   ├── shiba_run.m / shiba_run.h            # KASLR → krw_init → Duo RemoteCall → 清理
    │   ├── shiba_target.m / shiba_target.h      # 精确机型/版本门禁
    │   └── remotecall/
    │       ├── shiba_pet_install.inc            # ★ SpringBoard 宠物安装器（全部 RemoteCall）
    │       └── duo_milestone.m                  # RCDuoRunOverlay 改为调用安装器
    ├── resources/
    │   ├── shiba-sprites/                        # 77 个精灵 PNG（8 小跑 + 7 组特效 + blank）
    │   ├── kernelcache.iPhone19,2-24A446        # 打包好的 kernelcache
    │   └── kernelcache.iPhone19,2-24A446.manifest.json
    ├── tools/
    │   ├── gen_sprites.py                       # 矢量柴犬 → PNG（cairosvg）
    │   ├── make_docs.py                         # 预览图 / GIF
    │   ├── ipsw_kernelcache.py                  # IPSW Range 提取 kernelcache
    │   └── package_kernelcache.sh               # 一键打包 + 校验 + manifest
    └── docs/                                    # 预览图、GIF、交互式 HTML 预览
```

## 6. 致谢（同 Terminus）

* [0xjohnny](https://x.com/0xjohnny) — ANE 内核漏洞利用
* [@ecc521](https://x.com/ecc521) — 释放页 KASLR slide 恢复
* [forcequit](https://x.com/forcequitOS) — RemoteCall
* [htrowii](https://x.com/htrowii) — ANE 研究
* [weezerOSINT](https://x.com/weezerOSINT) — 协调与 Zword
* [libgrabkernel2](https://github.com/alfiecg24/libgrabkernel2) · [XPF](https://github.com/opa334/XPF) ·
  [darksword-kexploit-fun](https://github.com/wh1te4ever/darksword-kexploit-fun) ·
  [Dopamine](https://github.com/opa334/Dopamine) · [libkrw](https://github.com/Siguza/libkrw)
* 字体：ZCOOL KuaiLe（仅用于生成精灵里的「汪!」「Zzz」字样）
