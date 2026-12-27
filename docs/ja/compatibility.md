# tkinterを使うライブラリ

[English](../compatibility.md) | 日本語

tkinterの上に作られた有名なライブラリが、`python3 -m tuitkinter`で動くかどうかです。CIではなく、コンテナの中で手で確かめた結果なので、ここに書いた版についてだけ言えることです。

## 結果

2026-12-27に、tuitkinter 0.3.0の後の開発版(次の版として出す予定)で、Debian 12(Python 3.11、Tcl/Tk 8.6)とFedora 45(Python 3.15、Tcl/Tk 9.0)の上で確かめました。どちらもx86_64です。両方で同じ結果でした。

| ライブラリ | 版 | 結果 | 補足 |
|---|---|---|---|
| [CustomTkinter](https://github.com/TomSchimansky/CustomTkinter) | 6.0.0 | 制限付きで動く | `--pixels 8x16 --opts x11`を付けて動かします。ボタン、入力欄、チェックボックス、スイッチ、オプションメニュー、スライダー、タブ、スクロールする枠は動きます。`CTkScrollableFrame`はLinuxではボタン4と5だけに結び付けているので、`x11`(`wheel:buttons`)を付けないとマウスホイールでスクロールしません。角丸は専用のフォントで描かれていて、その字形が角に文字(`G`、`H`、`M`)として見えます |
| [tksheet](https://github.com/ragardner/tksheet) | 7.6.0 | 動く | マウスとキーボードでの選択、セルの編集、マウスホイールが動きます。一部の行の後に空いた行が入ります |
| [ttkbootstrap](https://github.com/israel-dryer/ttkbootstrap) | 2.2.12 | 制限付きで動く | テーマの色と部品は動きます。ttkbootstrapが画像で描く部分(丸いトグル、入力欄の枠、進み具合の棒の色)は描かれません。tuitkは、画像で描くttkの部品を描かないためです |
| [matplotlib](https://matplotlib.org/)(`TkAgg`) | 3.11.2 | 制限付きで動く | `--pixels 8x16`を付けて動かすと、`plt.show()`で図が開きます。図、クリック、ナビゲーションのツールバーは動きますが、ツールバーのアイコンは数セルの大きさしかなく見えにくいので、matplotlibのキー(`p`、`o`、`h`、`s`)の方が使いやすいでしょう。[Pillowとmatplotlib](python.md#pillowとmatplotlib)を見てください |
| [Pillow](https://python-pillow.org/)の`ImageTk` | 13.0.0 | 動く | `PhotoImage`、`BitmapImage`、`getimage()` |
| `turtle` | 標準ライブラリ | 動く | 描画、クリック、`turtle.mainloop()` |
| `messagebox`、`simpledialog`、`filedialog`、`colorchooser` | 標準ライブラリ | 動く | |
| IDLE | 標準ライブラリ | 制限付きで動く | シェルが開いてコードを実行できます(`python3 -m tuitkinter -m idlelib`)。ただし横の欄が狭く、プロンプトの`>>>`が`>`と見えます |

「動く」は、起動して、確認をすべて通ったものです。「制限付きで動く」は、確認の大半を通ったもの、または見た目が正しくないものです。見た目は、本物の端末で撮った画面で判断しました。

## 分かっている問題

ライブラリではなく、tuitkの問題です。

- **画像で描くttkの部品。** 画像で組み立てたテーマ(ttkbootstrap、`ttk::style element create ... image`)は描かれず、部品はtuitkの見た目のままになります
- **小さなアイコン。** 16〜24ピクセルのアイコンは数セルにしかならず、見分けにくくなります。プログラムの側で、`tuitk::imagetext`で代わりに出す文字を指定できます([使い方](usage.md)を見てください)
- **IDLEの横の欄**が、中身より狭くなっています

## 自分で確かめる

ライブラリごとに、[tools/compat/cases](../../tools/compat/cases)に小さなプログラムがあります。どれも、[`tuitkinter.testing`](python.md#画面なしでのテスト試験的)でメモリ上の画面を操作する確認を持っています。[tools/compat/run.py](../../tools/compat/run.py)が、それぞれを別のプロセスで動かして表を出します。[tools/compat_docker.sh](../../tools/compat_docker.sh)は、これをコンテナの中で動かします。ライブラリはコンテナの中でPyPIから入れるので、手元の機械には何も入りません。

```sh
tools/compat_docker.sh                          # Debian 12。画面とログはcompat-out/に出る
COMPAT_IMAGE=fedora:latest tools/compat_docker.sh
TUITK_OPTS=x11 tools/compat_docker.sh customtkinter_demo    # tuitkの指定はコンテナに渡す
make sdist && COMPAT_TUITKINTER=dist/tuitkinter-0.3.0.tar.gz tools/compat_docker.sh   # PyPIでなく手元のsdistで
DOCKER=podman tools/compat_docker.sh
python3 -m tuitkinter --pixels 8x16 tools/compat/cases/customtkinter_demo.py   # 一つを自分で見る
```

ライブラリを足すときは、`tools/compat/cases`にファイルを置き、窓を作って返す`build()`と、`check_...(screen, window)`という関数を書きます。パッケージは`tools/compat_docker.sh`の`LIBRARIES`に足します。
