# UE5 多人联机 1v1 对战（UE 5.8 · C++）

基于 Unreal Engine 5.8 C++ 的双人联机小游戏：使用 Online Subsystem Steam 建房 / 输入相同房间号加入，进入同一张地图后通过对战大厅开始 1v1 回合制"穿墙狙击"对局。

## 玩法规则

- 2 名玩家：房主（Listen Server 本机玩家）与加入者。
- 每人 3 点 HP：打中身体 -1 HP，打中头部直接淘汰；HP 归零或被爆头则对局结束，当前射手获胜。
- 回合流程（`Lobby → Hiding → Aiming → Resolving → Hiding … / GameOver`）：
  1. 开局房主先当射手，加入者先当藏身者；
  2. **Hiding（5 秒）**：射手屏幕短暂变黑，藏身者在墙后随机位置出生，可左右移动并切换姿态；
  3. **Aiming**：射手用鼠标瞄准并开枪；每一枪都会在砖墙上打出一个洞（洞口为连续 3~9 块砖），同时沿射线检测是否命中藏身者；
  4. **Resolving（1.5 秒）**：展示命中结果；未淘汰则交换射手 / 藏身身份，进入下一回合。
- 藏身姿态：`1` 站立；累计开枪 6 次后解锁 `2` 变小；累计 12 次后解锁 `3 / 4` 侧躺（左右），不同姿态的受击碰撞体形状不同。
- 砖墙：60 列 × 50 行（单块 10 × 4 × 4 cm，隔行错缝 2.5 cm），共 3000 块实例。砖块无碰撞，命中与留洞全部由服务器按射线解析计算。

## 操作

| 角色 | 操作 |
|---|---|
| 射手 | 鼠标瞄准，滚轮缩放视野，鼠标左键开枪 |
| 藏身者 | `A / D`（或方向键）左右移动；侧躺时 `W / S`（或上下键）调整高度；`1 / 2 / 3 / 4` 切换姿态 |
| 大厅 | 加入者点 `READY`，房主点 `START GAME`；结算后房主可点 `PLAY AGAIN` 在本地图内重置对局 |

## 技术点

- **联机流程**：`UMutiplayerSubsystem` 封装 Online Subsystem 的创建 / 查找 / 加入 / 销毁 Session。房间号写入 Session 元数据（`ServerName` / `SERVER_NAME`），加入端按房间号过滤搜索结果；`JoinSession` 后用 `GetResolvedConnectString` 拿连接地址并 `ClientTravel`。
- **UE 5.8 适配**：5.8 中 `OnlineSubsystemSteam.SteamNetDriver` 已不存在，NetDriver 会静默回退为 `IpNetDriver`，导致无法连接 `steam.<SteamID>:7777` 地址。解决办法是启用 `SteamSockets` 插件，并在 `Config/DefaultEngine.ini` 中将 `GameNetDriver` 配置为 `/Script/SteamSockets.SteamSocketsNetDriver`（fallback 保留 `OnlineSubsystemUtils.IpNetDriver`）。
- **服务器权威**：`ADuelGameMode` 只在服务器存在，负责大厅校验、回合状态机、开火结算、扣血、破洞与重开；客户端只读 `ADuelGameState` / `ADuelPlayerState` 上的复制属性，所有请求走自己 `ADuelPlayerController` 上的 `Server_` RPC。
- **网络复制**：
  - 状态用 `Replicated` / `ReplicatedUsing` 属性 + `DOREPLIFETIME`，如阶段 `Phase`、破洞数组 `BrokenCells`、血量 `HP`、准备 `/` 房主标记等；
  - 状态变化类请求（准备、开始、开火、切姿态）用 `Reliable`，高频的瞄准方向用 `Unreliable` 并以 20Hz 节流；带 `WithValidation` 的 RPC 在服务器校验非法参数（NaN、方向长度、枚举范围）；
  - 房主在 `PostLogin` 中通过 `PC->IsLocalController()` 判定，不依赖玩家下标。
- **砖墙（`AWallGrid`）**：用普通 ISM（非 HISM，避免聚类树异步重建导致的闪烁）构建 3000 块砖 + 3000 块描边实例；隐藏砖块用 `UpdateInstanceTransform` 缩放为 0，不用 `RemoveInstance`（会挪动末尾实例、破坏逻辑下标）。破洞状态以 `TArray<uint8> BrokenCells` 复制，`OnRep` 后与本地状态做 diff，只更新变化的实例。
- **射线解析**：开火时先把射线变换到墙体局部空间，与墙平面 `X = 0` 求交得到局部 `(Y, Z)`，再按砖高与行错缝偏移换算成行列；角色命中用 `LineTraceSingleByObjectType(ECC_WorldDynamic)`，只检测角色身上的受击碰撞体，`GetComponent() == HeadSphere` 判爆头。
- **界面**：C++ Slate 叠加层（`Duel/DuelHUD.cpp`）显示大厅、HUD 与结算，只读取复制状态；主菜单沿用 `UI/StartMenuWidget`。

## 目录结构

```
Source/MutiPlayerLearn/
├── Duel/                  # 1v1 对战玩法
│   ├── DuelGameMode.*     # 服务器权威：大厅、回合状态机、开火结算、重置
│   ├── DuelGameState.*    # 复制状态：阶段、当前射手/藏身者、破洞、瞄准方向等
│   ├── DuelPlayerState.*  # 复制状态：HP、准备、房主标记、姿态等
│   ├── DuelPlayerController.* # 输入、Server/Client RPC、本地视图
│   ├── DuelCharacter.*    # 受击碰撞体、视角、激光表现
│   ├── WallGrid.*         # ISM 砖墙、射线换算、破洞刷新
│   ├── DuelHUD.*          # Slate 界面
│   └── DuelTypes.h        # 枚举与常量
├── OnlineSubSystem/       # Steam Session 创建 / 查找 / 加入
├── UI/                    # 主菜单
└── ...                    # 项目模板自带角色与 Variant 关卡（未参与玩法）
```

## 运行与验证

- 环境：UE 5.8、Win64、Visual Studio 2022（C++ 工具链）。
- 编辑器本地验证（不需要 Steam）：打开工程 → Play 下拉菜单选择 `Net Mode: Play As Listen Server`、`Number of Players: 2` → 第一个窗口为房主（服务器），第二个窗口为客户端。
- Steam 联机：双方登录 Steam 客户端后一方建房、另一方输入相同房间号加入。

## 测试情况

- 编辑器 PIE 双窗口（Listen Server + 客户端）：大厅准备 → 开局 → 回合交换 → 结算 → 再来一局完整对局通过；
- Steam 双机（打包版）：建房、输入相同房间号加入与对局流程测试通过。

## 范围说明

- 仅支持 2 人；
- 对局中途离开不保存进度，不支持断线重连恢复对局。

## 开发说明

联机基础流程（Session 创建 / 查找 / 加入 / 进地图）跟随教程搭建；UE 5.4 → 5.8 的适配与 `Duel/` 玩法为 AI 辅助编码，作者负责规则拆分、联调、测试与修改。
