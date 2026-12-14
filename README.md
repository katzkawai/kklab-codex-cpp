# C++ フレンチブルドッグ・アニメーション

C++17のCPUレイトレーサーで、フレンチブルドッグが動く8秒の動画を生成します。
フォーン色の短毛、黒いマズル、立ち耳、胸の白い毛、濡れた目と鼻を3Dで表現しています。
前半は顔の向いている方向へ前進し、後半は立ち止まって首を傾けます。まばたき、呼吸、耳と短い尾の動き、舌の動きも時間から計算します。
実写や実在の犬の忠実な再現ではなく、形状を簡略化したオリジナルの3D CGです。

本プロジェクトは **GPT 6 Astra** を用いて作成しました。

## 公開ページ

[GitHub Pagesで動画を見る](https://katzkawai.github.io/kklab-codex-cpp/)

`index.html` と `style.css` による静的ページです。動画は操作ボタンで再生でき、スマートフォンのインライン再生にも対応しています。外部フォントやJavaScriptライブラリは不要です。

## 作成済みの動画

- `output/french_bulldog.mp4`：960 × 540、24 fps、8秒、H.264、音声なし
- `output/preview.png`：静止画プレビュー

![フレンチブルドッグの3Dアニメーションのプレビュー](output/preview.png)

動画プレイヤーでMP4を開いてください。

```bash
xdg-open output/french_bulldog.mp4
```

## Canvaの参考動画

[公開ページの参考動画欄](https://katzkawai.github.io/kklab-codex-cpp/#reference)に、Canvaで作成した「フレンチブルドッグの小さな一歩 — 前進する8秒.mp4」を掲載しています。
C++版のプレビュー画像を参考にCanvaで生成した動画で、犬が前進して止まり、首を傾けます。

- `output/canva_french_bulldog.mp4`：1280 × 720、24 fps、約8.06秒、H.264 / AAC
- `output/canva_preview.jpg`：参考動画の冒頭フレーム
- [Canvaの元動画を開く](https://www.canva.com/V/VAHdu5IW0aI)

参考動画もリポジトリ内に保存し、GitHub Pagesから直接配信します。
映像・音声は再エンコードせず、Web再生を始めやすいようMP4のメタデータを先頭に配置しています。

## コンパイルと動画生成

必要なものはC++17対応コンパイラ、CMake、FFmpegです。
元の立方体サンプルもビルドする場合はX11・OpenGL開発ライブラリも必要です。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
./render_video.sh output/my_bulldog.mp4
```

`render_video.sh` はC++プログラムをビルドして全192フレームを生成し、FFmpegでMP4に圧縮します。
中間画像は一時ディレクトリに置かれ、終了時に削除されます。既存の動画は上書きしません。
描画はCPUで行うため、数分以上かかる場合があります。動画生成時のウィンドウ・GPU・ネットワーク接続は不要です。

X11/OpenGL開発ライブラリのない環境では、最初のCMakeコマンドに `-DBUILD_CUBE=OFF` を追加してください。

## 描画設定を変える

```bash
# 任意の時刻の静止画（PPM）
./build/bulldog_render --still 5.5 --samples 32 --output output/still

# 720pで生成。出力先には新しいディレクトリを指定してください。
./build/bulldog_render --width 1280 --height 720 --fps 24 --seconds 8 \
  --samples 24 --output output/frames_hd
ffmpeg -framerate 24 -i output/frames_hd/frame_%05d.ppm \
  -c:v libx264 -crf 18 -pix_fmt yuv420p -movflags +faststart output/bulldog_hd.mp4

./build/bulldog_render --help
```

`--samples` を増やすと影の粒状感が減り、処理時間が伸びます。
PPMの連番は約 `幅 × 高さ × 3 × フレーム数` バイトの容量を使います。
MP4の `yuv420p` 変換には偶数の幅と高さを指定してください。

## 実装

`bulldog.cpp` に形状・表情・描画、`gait.h` に前進と足運びの計算をまとめています。

- 楕円体と関節の階層変換で体、顔、四肢を作成。
- `gait.h` で前進と歩幅を同期。接地中の足先は床に固定し、遊脚中に次の着地点へ運びます。
- BVHで交差判定を高速化し、CPUスレッドで行単位に並列描画。
- 隣接する毛の面の法線を補間し、接続部分を滑らかに表現。
- 面光源の影、近接遮蔽、毛の色と法線の微細な変化、ハイライトで質感を表現。
- 固定乱数で再現可能なアンチエイリアス処理を行い、フィルム調の階調変換で出力。

C++版の形状と画素の生成はC++で行います。FFmpegは連番画像の動画圧縮にだけ使用します。
C++版では外部モデル、画像素材、AI生成画像は使いません。

## 歩行の検証

```bash
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

体が後退しないこと、接地中の足先が滑らないこと、足運びが連続すること、停止後は全脚が床に着くことを検証します。

## 元の立方体サンプル

元の `main.cpp` と `moving_cube` も残しています。
X11またはXWaylandのデスクトップ上で実行できます。

```bash
./build/moving_cube
```

Spaceで一時停止・再開、Rでリセット、Escで終了します。

## GitHub Pagesへの公開

公開元は `gh-pages` ブランチのルートです。`.nojekyll` を置き、HTML・CSS・動画をそのまま配信します。

変更を `main` にコミットした後、次のコマンドで更新できます（強制プッシュは不要です）。

```bash
git push origin main
git push origin main:gh-pages
```

初回に自動で有効化されない場合は、リポジトリの **Settings → Pages → Deploy from a branch** で `gh-pages` / `/ (root)` を選択してください。
