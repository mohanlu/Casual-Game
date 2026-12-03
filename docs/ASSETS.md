# 游戏素材

## 角色与枪械

正常和受伤的玩家都使用 `player_parts.png` 的无腿上半身和步枪选区。两者绕角色中心随鼠标转动，受伤时上半身短暂偏红。碰撞框边长为 32 世界单位，保持轴对齐。僵尸正常状态使用 `zombie_portrait.png`，碰撞框边长为 24 世界单位。玩家死亡以及僵尸受伤、死亡的图片取自 `atlas.png`。

| 部件 | 源选区（x, y, 宽, 高） |
|---|---|
| 玩家上半身 | 166, 172, 346, 303 |
| 默认步枪 | 99, 907, 439, 103 |

默认枪械参数位于 `include/zombie/weapon_model.h`。替换时把枪口朝右的透明 PNG 放到 `src/images/`，或者填写现有图集的选区。

```cpp
zombie::WeaponModel model;
model.texturePath = "images/my_rifle.png";
model.source = {};           // 读取整张独立 PNG
model.size = {24, 6};         // 显示宽高，单位为世界单位
model.grip = {7, 3};          // 握把在显示矩形内的位置
model.attachment = {8, 4};    // 握持点相对玩家中心的偏移
model.muzzle = {24, 3};       // 枪口在显示矩形内的位置
player.setWeaponModel(model);
```

`Player::weaponMuzzlePosition()` 返回随玩家位置和朝向更新的世界坐标，供后续射击使用。

## 图集与资源分发

`atlas.png` 大小为 160×64 像素，每格 32×32。下面的行列从 0 开始。[图集预览](assets-preview.png) · [生成记录](imagegen-prompts.json)

| 行／列 | 0 | 1 | 2 | 3 | 4 |
|---|---|---|---|---|---|
| 0 | 原玩家正常 | 原玩家受伤 | 玩家死亡 | 原僵尸正常 | 僵尸受伤 |
| 1 | 僵尸死亡 | 弹药 | 回血物品 | 地面 | 墙体 |

`back.png` 用于键位页和设置页的返回按钮，`ui.ttf` 是用户提供的文泉驿点阵宋体 16px 转换版。构建将素材和字体授权文件复制到可执行文件旁的 `assets/images/`，并清除构建目录里已经从源目录移除的 PNG 和 TTF。分发时保留完整的 `assets/` 目录。[资源来源与授权](../src/images/NOTICE.md)

<details>
<summary>上半身与僵尸头像生成提示词</summary>

上半身与步枪

> Create one modular 2D game sprite atlas for the referenced tiny top-down survivor. This is a NEW clean pixel-art layered sprite sheet, same olive drab/brown tactical survivor palette. Square canvas, exactly 2 by 2 equal cells, fully TRANSPARENT background, no text, no grid. All objects viewed strictly from overhead, facing EAST/right; crisp pixel-art, limited colors, dark outlines. TOP LEFT cell: torso/head/arms ONLY, round brown-haired head over olive tactical vest, two bent arms extending to the right in a holding pose with small tan hands, absolutely NO GUN, NO LEGS, NO BOOTS. Center body at cell center. TOP RIGHT cell: ONE isolated olive trouser leg ending in a dark boot pointing right, horizontal, centered, no other body parts. BOTTOM LEFT cell: ONE isolated compact rifle, dark steel barrel pointing right, wood stock on left, top-down view, thin horizontal silhouette, no hands or person. BOTTOM RIGHT cell: completely empty transparent. Keep each component entirely inside its cell with generous transparent padding. All parts must be individually separable by quadrant; no shadows outside silhouettes, no backdrop, no labels.

僵尸头像

> Use case: game-sprite. Generate one original square portrait texture for a tiny walking zombie in a 2D survival game. Front-on flat pixel art face, strict square silhouette cropped edge-to-edge, entire square filled with the character, no surrounding margin. Dull moss and pale celery skin, a short asymmetrical ragged near-black hair fringe in the upper left, two recessed charcoal eye sockets with one small pale ochre eye, lilac shadows at temples, a crooked dark grimace with two light teeth. Stylized, no gore. Readable at 24 display pixels. Design on an apparent 16 by 16 pixel grid with large square color clusters, about 10 flat colors, hard edges, even flat lighting and a sparse dark outer pixel rim. Exactly one head, only face and hair, no torso, no typography, no props, no shading outside the silhouette, no 3D or perspective. Original character and pixel arrangement, suitable for a dark slate top-down map.

</details>
