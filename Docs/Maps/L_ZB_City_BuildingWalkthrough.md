# L_ZB_City 建筑试走清单

在 UE 5.9 中打开 `/Game/ZB/Maps/Raids/City/L_ZB_City`，在 **世界大纲** 粘贴表中的 Actor 名称，选中后按 `F` 聚焦。遇到同名实例时，用「细节 → 变换 → 位置」核对坐标。坐标是 UE 世界坐标 `X / Y / Z`，单位为厘米，取最近的整数。两张参考图的网格单位为米，`+Y` 向上，`+X` 向左。 [桥头街区放大图](L_ZB_City_Bridgehead.png) · [全城平面图](L_ZB_City_Overview.png)

## 首轮试走

从主桥入城坡道沿街检查 B01–B04，再到 B05 试两扇街侧门。B05 有独立室内网格和桌椅，优先作为室内照明候选。若餐馆入口受阻，接着试 B06 和 B07。下表的建筑、门和室内网格已在关卡中核对，通行结果留给人工试走填写。

| 编号 | 建筑 | 世界大纲 Actor | 位置 X / Y / Z（cm） | 试走位置 | 结果 |
| --- | --- | --- | --- | --- | --- |
| B01 | 桥头工业小楼 | `SM_Bld_Industrial_Small_01 (4)` | `1158 / -10042 / 0` | 查朝街的带路障门及侧边是否还有现成开口。门 Actor `SM_Bld_Industrial_Small_01_Door_01`，位置 `963 / -9911 / 13`。 | 待试走 |
| B02 | 桥头高楼首层 | `SM_Bld_HighRise_Large_01_Interior_Base_01 (2)` | `2400 / -9150 / 0` | 从临街开口贴边走到首层，观察玻璃或门框是否挡路。 | 待试走 |
| B03 | 桥头中型商业楼 | `SM_Bld_Commercial_Medium_01 (2)` | `2350 / -7450 / 0` | 沿临街玻璃面查已有入口，走过门槛后试一次原路退出。 | 待试走 |
| B04 | 沿街中型高楼首层 | `SM_Bld_HighRise_Medium_01_Interior_Base_01` | `1650 / -5750 / 0` | 找首层现成开口，检查室外到首层的高差和通道。 | 待试走 |
| B05 | 餐馆 | `SM_Bld_Diner_01` | `-1550 / -2113 / 0` | `+X` 街侧分别试 `SM_Bld_Diner_Door_01`（`-1086 / -2009 / 156`）与 `SM_Bld_Diner_Door_01 (1)`（`-1086 / -2218 / 156`）。如能进入，沿 `SM_Bld_Diner_Interior_01` 的桌椅区走到深处再退出。 | 待试走 |
| B06 | 中型市场 | `SM_Bld_Market_Medium_01` | `-5000 / -4050 / 0` | 找 `SM_Bld_Market_Medium_01_Door_01`，位置 `-3183 / -4380 / 18`。试门槛和进门后的首层地面。 | 待试走 |
| B07 | 汽车旅馆 | `SM_Bld_Motel_01 (1)` | `-6267 / -2681 / 0` | 沿外廊找一层客房门，先试 `SM_Bld_Motel_Door_04`，位置 `-6554 / -2830 / 22`。 | 待试走 |

## 扩展对照

| 编号 | 建筑 | 世界大纲 Actor | 位置 X / Y / Z（cm） | 试走位置 | 结果 |
| --- | --- | --- | --- | --- | --- |
| B08 | 咖啡店 | `SM_Bld_Cafe_01` | `1350 / 5300 / 0` | 查临街玻璃和现有门口，记录是否存在能走入的首层。 | 待试走 |
| B09 | 教堂 | `SM_Bld_Church_01` | `-4050 / 4750 / 0` | 试正立面入口、台阶和门后空间。 | 待试走 |
| B10 | 公寓 | `SM_Bld_Apartment_01` | `-1250 / 6900 / 0` | 沿底层外墙查入口，记录首层是否有连续地面。 | 待试走 |
| B11 | 汽修店 | `SM_Bld_AutoRepair_01` | `-8039 / 9166 / 1` | 比较车库门和人行门，记录室内深处与入口的亮度差。 | 待试走 |
| B12 | 医院地标旁的直升机坪楼 | `SM_Bld_Commercial_Medium_01` | `4680 / 11980 / 0` | 用屋顶 `SM_Bld_HeliPad_01` 确认建筑，只查街面首层入口。 | 待试走 |
| B13 | 北侧砖仓库 | `SM_Bld_Warehouse_Brick_01` | `3350 / 20850 / 0` | 查装卸门和人行门。能进时检查入口、大跨室内和退出路线。 | 待试走 |

## 试走记录

- 每栋先用第一人称正常走，记录门口、门槛、首层地面和原路退出的结果。需要区分镜头遮挡时按 `H` 切换第三人称，用同一个入口复核。
- 结果可记为「可进可出」「仅门口可达」「门或路障挡住」「开口被碰撞挡住」「无连续室内地面」。入口受阻时附入口 Actor 或坐标，以及一张碰撞视图截图。保留现有门、碰撞及建筑布置。
- 能通行的室内，在相同画质、曝光与视角下拍三张基线图，分别站在门外、门内和最暗处。先记录最暗位置和是否影响看路，之后只在选定室内试调 `Lumen Skylight Leaking`。

建议每条结果用一行记录 `编号 | 入口 Actor 或坐标 | 通行结果 | 最暗位置 | 截图`。

## 资源与照明基线

内容浏览器中的 `ZB/Environment/City/Buildings` 包含 `PAL_ZB_City_BuildingMeshes`（建筑主体和构件，140 项）和 `PAL_ZB_City_EntranceMeshes`（门窗、玻璃和封堵件，57 项）。`ZB/Environment/City/Lighting` 中的 `PAL_ZB_City_AmbientLighting` 索引天空球和云环所用的 5 项资源。三个标签仅用于编辑器资产归类，引用原目录中的资源。

照明 Actor 继续保存在 `L_ZB_City`，在世界大纲可搜索 `SkyLight`、`Light Source`、`Sky Sphere`、`ExponentialHeightFog` 和 `PostProcessVolume`。当前 `SkyLight` 使用场景捕获，`PostProcessVolume` 的 `Skylight Leaking` 及 `Full Skylight Leaking Distance` 覆盖项均未勾选。以这套设置作为试走基线。
