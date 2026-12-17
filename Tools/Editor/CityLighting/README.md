# L_ZB_City 室内补光检查

这是 UE 5.9 编辑器工具。使用项目 Unreal MCP 连接实际编辑器，打开 `L_ZB_City`，在关卡保存前后分别执行检查。

## 体积配置

- 使用有边界的原生 Post Process Volume，并放入 `ZB/Lighting/IndoorDay`。名称沿用 `PPV_ZB_Indoor_<建筑编号>_<房间或楼层>_Dark`，保留 `ZBIndoorDay` 标签。
- 深暗室内使用 `Skylight Leaking = 0.65`、`Full Skylight Leaking Distance = 200 cm`、权重 `1`、边缘混合半径 `26 cm`。此前验收的弱补光体积、手工修复体积和 B11 的较高优先级特例继续沿用各自配置。只启用漏光强度和距离两项覆盖。
- 用首层、各楼层和楼梯实际室内轮廓成形。独立区域分别建模，沿同参数相邻体积的连接线检查中间点，门口从室外到室内逐点检查。根据现有地板、墙体、天花板和实际摄像机高度调整，留出 Blend Radius。
- 先确认同优先级的重叠体积使用一致参数，再确认有效曝光、摄像机和主 PPV 没有重复覆盖漏光。未来玩家滑块应通过 `ZBIndoorDay` 发现正式补光体积，保持不同配置的相对权重和 B11 特例。开发者统一管理距离。

## 运行覆盖审计

在编辑器中选中新增或修改建筑的墙、楼板、顶棚及结构网格，可直接生成各楼层的候选点。按建筑分别选中，以免相邻建筑参与墙面判断。

```python
editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = city_world()
route = await StructureSampler(world).route("B050", editor_actors.get_selected_level_actors())
await VolumeSampler(world).capture({"routes": [route]}, Path(r"D:\audit\native.json"))
```

需要核验门口、转角、楼梯和已知室外控制点时，另准备实际测试路线。

1. 准备包含 `routes` 的 JSON。每条路线包含 `id`、`building_id` 和 `samples`。每点包含三维厘米坐标 `position` 及 `kind`。确认的室内和室外分别标记 `interior`、`exterior`，门槛标记 `threshold`，自动几何推测标记 `candidate`。室内点应明确预期强度与距离，尤其是特例。
2. 通过 Unreal MCP 的 `execute_python` 读取此目录的 `sample_native.py`，在当前编辑器世界执行以下代码。PIE 已开始时可以选择该 PIE 世界。

   ```python
   source = json.loads(Path(r'D:\audit\seeds.json').read_text(encoding='utf-8-sig'))
   await VolumeSampler(city_world()).capture(source, Path(r'D:\audit\native.json'))
   ```

3. 在项目目录执行以下命令。

   ```powershell
   python Tools/Editor/CityLighting/audit_coverage.py D:/audit/native.json D:/audit/coverage.json
   ```

4. 查看覆盖缺口、边缘混合、参数冲突、室外受影响点和未能查询的刷体。在实际第一人称 PIE 中走进和退出，经过门槛、楼梯和各层，记录贴墙、转头、静止及往返的连续画面。几何推测和直线胶囊扫掠独立记录。候选点、输入受阻和楼层不可达均不能作为通过。

脚本通过原生 BrushComponent 距离取样。稀疏格点容易错过窄接缝，门槛和内部接缝需另外添加横断面采样。缺少 `VolumeGuid` 的等优先级异参数覆盖会提示顺序不确定。发生漏光稳定但亮度仍波动时，另做曝光锁定、屏幕追踪单变量 A/B 和渲染诊断。
