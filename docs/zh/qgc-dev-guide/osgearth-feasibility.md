# OSGEarth 接入与航线同步展示 — 实现步骤与工作量评估

## 现状简述

- **3D 视图**：基于 [Qt Quick3D](src/Viewer3D/Viewer3DQml/Models3D/Viewer3DModel.qml)（View3D），地形/建筑来自 OSM 解析（[OsmParser](src/Viewer3D/OsmParser.cc)、[CityMapGeometry](src/Viewer3D/CityMapGeometry.cc)、[Viewer3DTerrainGeometry](src/Viewer3D/Viewer3DTerrainGeometry.cc)），**未使用 OSG/OSGEarth**。
- **航线数据**：[MissionController](src/MissionManager/MissionController.h) 暴露 `visualItems`（QmlObjectListModel）和 `simpleFlightPathSegments`；[FlightPathSegment](src/QmlControls/FlightPathSegment.h) 提供 `coordinate1`/`coordinate2`（QGeoCoordinate）。当前 3D 在 [Viewer3DVehicleItems.qml](src/Viewer3D/Viewer3DQml/Models3D/Viewer3DVehicleItems.qml) 中消费这些数据，转成 ENU 本地坐标后用 Repeater3D + Line3D/Waypoint3DModel 绘制。
- **集成点**：Fly View 内创建 [PlanMasterController](src/FlyView/FlyView.qml)，其 `missionController` 与地图/3D 共用；OSGEarth 需接入同一 PlanMasterController，仅做“只读”航线同步展示。

## 架构选择（仅航线同步）

- **方案 A（推荐）**：新增**可选** OSGEarth 3D 视图（例如独立窗口或 Fly View 内另一 Tab），用 **QOpenGLWidget** 承载 `osgViewer::Viewer` + `GraphicsWindowEmbedded`，不替换现有 Qt Quick3D 视图。航线数据由 C++ 从 MissionController 拉取并驱动 osgEarth 的 Feature/Annotation 层。
- **方案 B**：用 OSGEarth 完全替代当前 3D 视图。改动面大、与现有 QML/Quick3D 耦合深，不满足“只做航线同步”的轻量目标，不推荐。

以下步骤按**方案 A**展开。

---

## 实现步骤

### 1. 依赖与构建（可选开关）

- 在 [cmake/CustomOptions.cmake](cmake/CustomOptions.cmake) 中增加 `option(QGC_OSGEARTH "Enable OSGEarth 3D globe (mission sync only)" OFF)`。
- 在 `cmake/find-modules/` 增加 FindOpenSceneGraph.cmake、FindosgEarth.cmake（或通过 vcpkg/Conan 提供），在 `QGC_OSGEARTH=ON` 时 `find_package(OpenSceneGraph REQUIRED)`、`find_package(osgEarth REQUIRED)`。
- 新建 `src/OSGEarth/CMakeLists.txt`，仅当 `QGC_OSGEARTH` 为 ON 时编译并链接 OSG、osgEarth、Qt5::Widgets（或 Qt6 OpenGL 等价）；与主工程一致使用 C++17 与 Qt 版本。
- 确保 QSurfaceFormat（OpenGL 版本/Profile）在 QApplication 创建前设置，与 OSG 需求一致，避免上下文冲突。

**产出**：开启 `-DQGC_OSGEARTH=ON` 可成功配置、编译，不开启时行为与现有一致。

---

### 2. OSGEarth 地球控件（C++）

- 实现 `OSGEarthWidget`（继承 `QOpenGLWidget`）：
  - 在 `initializeGL` 中创建 `osgViewer::Viewer`、`osgEarth::Util::MapNodeHelper` 等，使用 `GraphicsWindowEmbedded` 绑定当前 QOpenGLWidget 的 context/surface。
  - 使用 SingleThreaded 与 Qt 事件循环兼容；如需 GL3/Core Profile，安装 `GL3RealizeOperation` 并在 `realize()` 后再 show。
- 配置一个**最简地球**：影像层（如 WMS/XYZ 或内置默认）+ 可选地形（若仅航线可先不接复杂地形），保证全球可浏览即可。
- 在 `paintGL()` 中调用 `viewer->frame()` 驱动一帧渲染；处理好 resize、鼠标旋转/缩放（可复用 osgEarth 示例的 EarthManipulator 或类似）。

**产出**：独立可运行的小 demo 或嵌入到 QGC 的一个空白窗口中，能显示可操作的地球。

---

### 3. 航线数据桥接（Mission → OSGEarth）

- 在 C++ 中引入对 [MissionController](src/MissionManager/MissionController.h) 的依赖（通过 PlanMasterController 获取，与 [Viewer3DVehicleItems.qml](src/Viewer3D/Viewer3DQml/Models3D/Viewer3DVehicleItems.qml) 一致）。
- 实现 `MissionSyncLayer`（或类似命名）：
  - 订阅 `MissionController::visualItemsChanged` 以及 `simpleFlightPathSegments` 的变更（若模型有 countChanged 等可监听）；无直接信号时可轮询或通过 MissionController 的 existing 信号间接刷新。
  - 从 `visualItems` 中遍历有效航点（如 [Viewer3DVehicleItems.qml 中 isItemAcceptable](src/Viewer3D/Viewer3DQml/Models3D/Viewer3DVehicleItems.qml) 的 command 过滤），取 `coordinate`（QGeoCoordinate）→ 转成 osgEarth 的 `GeoPoint`/坐标序列。
  - 从 `simpleFlightPathSegments` 取每段 `coordinate1`、`coordinate2`，构建折线（Polyline）或连续点序列，与现有 [MissionLineView](src/FlightMap/MapItems/MissionLineView.qml) 逻辑对齐（含大圆/分段若需要）。
- 用 osgEarth 的 **Feature** + **FeatureNode**（或 Annotation 的 Line/PlaceNode）将上述几何添加到 MapNode 的 layer 上；航点可用图标或简单几何，航段用线。每次 MissionController 数据变化时**全量替换**该层内容即可（实现简单、满足“同步展示”）。

**产出**：MissionController 中航线/航点变更后，OSGEarth 球体上对应线段与点实时更新。

---

### 4. 与 QGC UI 集成

- **入口**：在 Fly View 左侧工具栏增加“OSGEarth 3D”按钮（或设置中增加“使用 OSGEarth 3D 视图”开关），与现有 3D 视图入口并列；仅在 `QGC_OSGEARTH=ON` 时编译并显示该入口。
- **控制器**：从 Fly View 的 [PlanMasterController](src/FlyView/FlyView.qml) 取得 `missionController`，以依赖注入或 Q_PROPERTY 方式传给 OSGEarth 控件（与 Viewer3DManager 获取 planMasterController 的方式类似，见 [Viewer3DModel.qml](src/Viewer3DQml/Models3D/Viewer3DModel.qml)）。
- **嵌入方式**：
  - **推荐**：将 `OSGEarthWidget` 放入 `QQuickWidget` 或 `QWidget` 容器，通过 `QWidget::createWindowContainer()` 嵌入 QML 的 `Item`（与 Qt 文档中嵌入 QWidget 的方式一致）。
  - 或使用独立 `QDialog`/副窗口，内部持有一个 `PlanMasterController` 或接收从 MainWindow 传入的 `missionController`。
- 若需与当前 3D 视图二选一，在设置中区分“Qt 3D 视图”与“OSGEarth 3D 视图”，避免同时创建两套 OpenGL 上下文导致的问题。

**产出**：用户可在 Fly View 中打开 OSGEarth 3D，看到与任务一致的航线展示，且与 Plan 视图编辑联动。

---

### 5. 测试与收尾

- 用例：新建/编辑/删除航点、加载任务、从飞机下载任务，确认 OSGEarth 中线段与航点与 2D 地图/现有 3D 一致；RTL、起飞点等特殊点可做简单区分（颜色/图标）。
- 平台：至少在 Windows 与 Linux 上构建并跑通；Mac 若需支持再处理 CGL/OpenGL 兼容。
- 文档：在 [build-faster.md](build-faster.md) 或构建说明中注明 `QGC_OSGEARTH` 选项及依赖（OSG、osgEarth、Qt Widgets）。

---

## 数据流示意

```mermaid
flowchart LR
    subgraph ui [Fly View / 设置]
        PlanMasterController
        OSGEarth_Entry[OSGEarth 3D 入口]
    end
    subgraph data [任务数据]
        MissionController
        visualItems[visualItems]
        segments[simpleFlightPathSegments]
    end
    subgraph osgearth [OSGEarth 模块]
        MissionSyncLayer[MissionSyncLayer]
        OSGEarthWidget[OSGEarthWidget]
    end
    PlanMasterController --> MissionController
    PlanMasterController --> OSGEarthWidget
    MissionController --> visualItems
    MissionController --> segments
    visualItems --> MissionSyncLayer
    segments --> MissionSyncLayer
    MissionSyncLayer --> OSGEarthWidget
    OSGEarth_Entry --> OSGEarthWidget
```

---

## 工作量估算（仅航线同步、方案 A）

| 阶段       | 内容                                        | 人天（估算）       |
| ---------- | ------------------------------------------- | ------------------ |
| 1. 构建与依赖 | CMake 可选、Find 脚本/包管理、Qt/OpenGL 兼容         | 2–4                |
| 2. 地球控件  | QOpenGLWidget + Viewer + 最简地球图层           | 3–5                |
| 3. 航线桥接  | MissionController 订阅、坐标转换、Feature 层更新     | 2–3                |
| 4. UI 集成 | 入口、PlanMasterController 注入、QWidget 嵌入 QML | 1–2                |
| 5. 测试与文档 | 多任务/平台验证、文档与选项说明                          | 2–3                |
| **合计**   |                                             | **10–17 人天**     |

- **下限（约 2 周）**：依赖简单（单平台、已有 OSG/osgEarth 包）、仅线段+点、无复杂样式。
- **上限（约 3.5 周）**：多平台/多编译器、RTL/起飞等样式区分、性能与稳定性打磨。

若后续需要“地形跟随线”、影像服务切换等，可在本方案上再扩展图层与配置，不改变“航线同步”的核心步骤与数据源（仍为 MissionController）。
