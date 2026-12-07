# Pro 通用内核能力对齐 MU300

范围：U30 Pro / F50 Pro 共用的 UMS9632、Linux 6.12.94 原生内核。
参考为 MU300 6.18.54 / 7.2.8 的实际配置及受版本控制的通用能力片段。
保留两款 Pro 的独立产品、卡源、电池和屏幕适配。

## 配置与交付

`native-capabilities.config` 收录虚拟化、vhost/VirtIO、BTF/eBPF/追踪、
MPTCP/组播路由/MPLS、USB/IP/UVC、文件系统/卷管理、大页及压力统计等
107 项显式设置。它由正式 `tools/u30pro-build.py` 入口合并，并在
olddefconfig 后逐项核对；缺依赖导致配置被丢弃时构建失败。

早期 `hardware-native-kexec-modem` 的 `CONFIG_KVM` 禁用断言已经移除。
保留 kexec、整机睡眠保护、禁用 kexec_file/crash_dump 的现有边界。
原生睡眠保护只处理系统 PM notifier，并不依赖 KVM 必须关闭。
6.12 KVM 在 EL2 不可用时返回 ENODEV；编译支持不代表实机必然有可用 EL2。

构建增加主机 dwarves/pahole 依赖。Image、vmlinux 和完整模块同时构建，
打包副本通过 llvm-strip 去掉 DWARF、保留 BTF 与加载元数据。
编译缓存的 .ko/.o 和 vmlinux 保留 DWARF，避免 vmlinux 变化后无法重建
模块的 split BTF。交付检查比对逐字节精简后的副本。
`u30pro-kernel-capabilities.py` 核对解析后的配置、Image 内嵌配置、
vmlinux/每个模块的 BTF；`verified_kernel()` 在安装模块前复用此检查，
防止配置已更新但仍组装旧 Image/模块。普通更新和差分仍使用既有完整模块
清单与三镜像适配路径，不增加运行时版本/哈希白名单或 APK 能力包。

## 副作用检查边界

- 通用能力不覆盖 Pro 的 MUSB/Type-C/PD、AIC SDIO、Trusty、SIPA、充电、
  电池、调频/空闲策略、地址宽度和启动参数。已对比变更前后的实际配置。
  KVM_COMMON 自动选中 PREEMPT_NOTIFIERS，为虚拟 CPU 提供调度通知；
  这不是改变抢占模型，原 PREEMPT/HZ/NO_HZ 策略保持不变。
- 只增加通用 PCI/VirtIO 支持，不引入 MU300 的 PCIe/WCN/USB3/充电器驱动。
  AIC 的构建及初始化仍选择 SDIO。Trusty IPC 的 VirtIO ID 为 13；新增
  网卡/块设备/控制台/气球等驱动使用不同 ID，不抢占这个 IPC 设备。
- 新增可选设备/传输驱动采用模块，不添加开机 modules.d 项、不启动虚拟机、
  容器、USB/IP 服务、摄像头或追踪会话。ftrace 沿用内核默认 nop。
- 保留非特权 BPF 默认关闭。未开启模块 BTF 不匹配放行或强制加载。
  挂死检测可用，但未开启新增的 softlockup/hardlockup/hung-task panic 默认。
  原有 PMIC 看门狗和用户配置不改。
- 新增内建能力和 BTF 会增加 Image/RAM 占用，PSI/挂死检测等也有记账或
  监测成本；不能把“没有启动采集会话”表述为完全零开销。
- 初版完整 Image 超过原生启动 arena。CIFS/SMB 客户端改为按需加载模块，
  保留 CIFS_XATTR 和原有协议能力；普通挂载通过文件系统别名加载。
  不放宽 boot/arena 边界，不调整根文件系统、NFS 或原生设备驱动。
- 不是把原始配置差异逐行复制：保留 Pro 的调度、供电、无线省电/监管库、
  栈映射和原生硬件选择。编译器/架构自动项与版本改名不作为缺功能处理。

## 验证记录

1. 配置闭合：初次发现 VirtIO 父菜单缺失，补齐后全部显式设置通过实际
   olddefconfig；原生平台与重启策略约束同时检查。
2. 原配置对照：Pro 的原生硬件、CPU 调频/空闲、HZ/抢占、地址宽度和
   CMDLINE 设置无差异。保留实际配置快照及比较结果于本机 work 调查目录。
3. 单元/交付/三镜像回归：104 项运行，102 通过、2 项因宿主缺 OpenWrt jsonfilter
   跳过；随后在现有 OpenWrt 容器执行对应调压、温控隔离 fixture，均通过。
   覆盖新增配置/ELF检查、公开构建、产品隔离、保留根、充电更新/撤销、
   CPU 调压/温控/空闲操作。测试不访问真实硬件。
4. 原生硬件逻辑回归：另执行 SDIO、SIPA、USB 角色、FGU、充电配置与 PD
   的 10 组现有 C/脚本测试，共 84 项通过，包含队列/回收竞态、分配失败、
   电池计量/充电状态与单独产品策略等隔离用例。
5. 完整 Image/模块/BTF 编译验收通过：316 个模块，Image 34,052,104 字节。
   保留编译缓存的 DWARF，解决旧精简缓存无法重生成 split BTF 的问题后，
   完整重链接全部模块并通过 Kbuild BTF 校验。原生源码适配校验同时通过。
6. 实际 Image 的原生 wrap_image 验证通过：payload memory 34,668,544 字节，
   arena 36,769,792 字节，未放宽 37,224,448 字节边界。全部 316 个精简副本
   保留 BTF/加载元数据、vermagic 正确，与逐个转换的编译产物一致；合计
   26,634,208 字节。depmod 生成 fs-cifs 自动加载别名和模块依赖；新增
   VirtIO 别名未匹配 Trusty IPC ID 13。

最终日志：`out/build-logs/20261202-160827-pro-capabilities-final-verified-88860/`。
编译日志：`out/build-logs/20261202-155845-pro-capabilities-incremental-btf-66451/`。
本机详细结果：`work/kernel-capability-audit-20261202/final-regression.json`。

构建中发现 pahole 的裸 `-j` 不受 make -j2 控制，并且单线程也需要额外
瞬时工作内存。保留 Kbuild BTF 参数，限制 pahole 单线程；仍维持 2 CPU、
4 GiB RAM 上限，仅允许构建 cgroup 使用现有 WSL swap 的最多 2 GiB。
未关闭 BTF、放行不匹配类型或降低模块校验。

源码测试夹具同时补齐当前已有的 Wi-Fi/蓝牙依赖 mock，避免对仅有平台标记的
临时测试根实际执行依赖安装。调压打包测试不再要求相邻 E5 专用实现与 Pro
逐字节相同，Pro 专用实现仍由既有原生 C 回归验证。未为测试修改这些生产路径。

本轮未刷写设备、未重启或更改充电/射频设置。离线结果不等于实机 KVM、
整机启动、耗电或吞吐验收。
