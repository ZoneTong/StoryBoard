# 线稿化相似度实验台

`LineArtConverter` 的调参与回归工具：单独编译一个小程序，把线稿结果落成 `outlines.json` + `strokes.png`，再用 `metrics.py` 与原图边缘比较。主程序不依赖本目录。

## 指标

- 真值边缘：原图缩到处理尺寸（默认长边 900）后逐通道求 Sobel 梯度取最大值，阈值 40。
- `recall`：真值边缘像素落在生成笔画 2 px 内的比例。
- `precision`：生成笔画像素落在真值边缘 2 px 内的比例。
- `f1`：两者调和平均。

指标偏宽松，适合横向比较参数，不适合当绝对分数。

## 构建与运行

Linux / macOS：

```bash
export QT_DIR=${QT_DIR:-$HOME/Qt/6.8.3/gcc_64}
g++ -O2 -std=c++17 -fPIC \
  -I"$QT_DIR/include" -I"$QT_DIR/include/QtCore" -I"$QT_DIR/include/QtGui" -I../../src \
  lineart_dump.cpp ../../src/lineart/LineArtConverter.cpp ../../src/lineart/LineArtPipeline.cpp \
  ../../src/lineart/LineArtPreprocessor.cpp ../../src/lineart/LineArtRegionExtractor.cpp \
  ../../src/lineart/LineArtBackground.cpp ../../src/lineart/LineArtContourProcessor.cpp \
  -o lineart_dump -L"$QT_DIR/lib" -lQt6Gui -lQt6Core
export LD_LIBRARY_PATH="$QT_DIR/lib"

IMG=$(ls ../../examples/*.png | head -n 1)
./lineart_dump "$IMG" run
PY=$(command -v python3 || command -v python)
"$PY" -m pip install pillow   # 首次运行需要 Pillow
"$PY" metrics.py run "$IMG"
```

Windows 在 Git Bash 中先准备 GCC 15 与 Qt 的 `PATH`，并把 `QT_DIR` 指向 `mingw_64`：

```bash
export PATH="/d/Qt/Tools/mingw1510_64/bin:/d/Qt/6.12.0/mingw_64/bin:$PATH"
QT_DIR=/d/Qt/6.12.0/mingw_64
```

其余命令相同，产物为 `lineart_dump.exe`；运行、指标脚本均可在 bash 下执行。

参数按键值对传入，留空即使用默认值：

```text
levels=6 colors=24 merge=48 adjmerge=48 minarea=12 minthick=1.0 tol=0.6 maxregions=0 side=900 width=1
bg=1 bgstep=10 bgdrift=200
```

`bg=0` 关闭背景抑制，回到只看面积与贴边的旧口径。

## 基线

示例图 1568×1712，默认档位“均衡”：

| 档位（bg=0，旧口径） | levels / merge / adjmerge / minarea / tol | 轮廓 | 点数 | recall | precision | f1 |
| --- | --- | --- | --- | --- | --- | --- |
| 保留细节 | 6 / 40 / 44 / 8 / 0.5 | 1088 | 15563 | 0.932 | 0.916 | 0.924 |
| 均衡（默认） | 6 / 48 / 48 / 12 / 0.6 | 900 | 15964 | 0.962 | 0.906 | 0.933 |
| 线条干净 | 6 / 64 / 56 / 20 / 0.8 | 551 | 10098 | 0.885 | 0.935 | 0.909 |
| 大块概括 | 6 / 80 / 56 / 32 / 1.0 | 429 | 6880 | 0.856 | 0.933 | 0.893 |

背景抑制上线后的均衡档（bg=1，`backgroundPixels` 175174 / 702000，扣掉 25% 的贴边黑底）：

| 轮廓 | 点数 | recall | precision | f1 |
| --- | --- | --- | --- | --- |
| 950 | 16382 | 0.965 | 0.908 | 0.935 |

## 背景抑制对照

径向渐变底 + 两个主体（400×300），同一张图只改背景参数：

| 配置 | 轮廓 | 背景像素占比 |
| --- | --- | --- |
| bg=0 | 3 | 0% |
| bg=1 bgdrift=56 | 15 | 75% |
| bg=1 bgdrift=200 | 2 | 81% |

整幅亮到暗的渐变累计色差约 130：56 只吃到外圈，剩下的色阶反而被描成更多同心环；200 能整片吃掉，浅底压到中灰（约 170）也够。

## 结论

- `colorLevels=6` 最稳；更高会把明暗层次切成碎块。
- `paletteMergeDistance` / `adjacentMergeDistance` 在 44–52 是安全区，48 时小道具保留最好。
- `simplifyTolerance` 主要影响点数，对边缘重合指标影响很小，因此跟随档位在 0.5–1.0 取值。
- 产品默认 `maxRegions=0`（不截断）；块数超过 2000 时走 `adaptiveDownscale` 缩小处理尺寸重算，本实验台可用 `maxregions` 复现旧的截断结果。
- 背景抑制吃满 98% 以上时自动放弃（多半认错了），回落旧口径；`bgstep` 管“每像素允许的色差”，`bgdrift` 管“从画框算起的累计色差”。
