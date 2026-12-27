# tkinterを使うライブラリ

[English](../compatibility.md) | 日本語

tkinterの上に作られた有名なライブラリが、`python3 -m tuitkinter`で動くかどうかです。CIではなく、コンテナの中で手で確かめた結果なので、ここに書いた版についてだけ言えることです。

## 結果

2026-12-27に、tuitkinter 0.3.0で、Debian 12(Python 3.11、Tcl/Tk 8.6)とFedora 45(Python 3.15、Tcl/Tk 9.0)の上で確かめました。どちらもx86_64です。特に書いていないものは、両方で同じ結果でした。

| ライブラリ | 版 | 結果 | 補足 |
|---|---|---|---|
| [CustomTkinter](https://github.com/TomSchimansky/CustomTkinter) | 6.0.0 | 制限付きで動く | `--pixels 8x16`を付けて動かします。ボタン、入力欄、チェックボックス、スイッチ、オプションメニュー、スライダー、タブは動きます。`CTkScrollableFrame`は、Linuxではボタン4と5だけに結び付けているので、マウスホイールでスクロールしません(下を参照)。角丸は専用のフォントで描かれていて、その字形が角に文字(`G`、`H`、`M`)として見えます |
| [tksheet](https://github.com/ragardner/tksheet) | 7.6.0 | 動く | マウスとキーボードでの選択、セルの編集、マウスホイールが動きます。一部の行の後に空いた行が入ります |
| [ttkbootstrap](https://github.com/israel-dryer/ttkbootstrap) | 2.2.12 | 起動しない | テーマを、Pillowの`ImageTk`で作った画像で組み立てています。tuitkinterは`ImageTk`に対応していません |
| [matplotlib](https://matplotlib.org/)(`TkAgg`) | 3.11.2 | 動かない | 図を描くと、Tcl 8.6ではPythonごと落ち、Tcl 9では`TclError`になります。ナビゲーションのツールバーは、アイコンに`ImageTk`を使います |
| [Pillow](https://python-pillow.org/)の`ImageTk` | 13.0.0 | 対応しない | PNGに変えれば表示できます。[Pillowの画像](python.md#pillowの画像)を見てください |
| `turtle` | 標準ライブラリ | 制限付きで動く | 描画とクリックは動きます。`turtle.mainloop()`と`turtle.done()`がすぐに返るので、描き終えるとプログラムが終わります。代わりに`turtle.getcanvas().mainloop()`を呼んでください |
| `messagebox`、`simpledialog`、`filedialog`、`colorchooser` | 標準ライブラリ | 動く | |
| IDLE | 標準ライブラリ | Python 3.11: 起動しない<br>Python 3.15: 制限付きで動く | Python 3.11のIDLEは、`tkinter.font`などを`sys.modules`から消してから読み込み直します。tuitkinterではこれが失敗します。Python 3.15ではシェルが開いてコードを実行できますが、横の欄が狭く、プロンプトの`>>>`が`>`と見えます |

「動く」は、起動して、確認をすべて通ったものです。「制限付きで動く」は、確認の大半を通ったもの、または見た目が正しくないものです。見た目は、本物の端末で撮った画面で判断しました。

## 分かっている問題

ライブラリではなく、tuitkの問題です。

- **Linuxでのマウスホイール。** LinuxのTk 8.6はホイールをボタン4と5として伝えるので、Linux向けに書かれた多くのプログラムは`<Button-4>`と`<Button-5>`に結び付けます。tuitkは、Tk 9やWindowsとmacOSのTkと同じく、いつも`<MouseWheel>`として伝えます。`<Button-4>`と`<Button-5>`だけに結び付けたプログラムはスクロールしません。Tcl 9では、本物のTkでも同じです
- **`turtle.mainloop()`。** Tclのインタプリタのメインループ(`tk.mainloop()`)を直接呼びます。これは本物のTkの窓が開いている間だけ待つので、tuitkではすぐに終わります
- **tkinterのサブモジュールの読み込み直し。** `del sys.modules["tkinter.font"]`の後で、`import tkinter.font`が失敗します
- **`tuitkinter.testing`と`NoDefaultRoot()`。** `Screen`はtkinterの既定の窓から窓を探すので、IDLEのように`tkinter.NoDefaultRoot()`を呼ぶプログラムはテストできません
- **`PIL.ImageTk`とmatplotlibの`TkAgg`** は、Cで書かれた本物のTkの関数を呼びます。tuitkにはその関数がありません。`python3 -m tuitkinter`は、`ImageTk`で落ちるところを説明付きのエラーにしますが、`TkAgg`のほうはまだです

## 自分で確かめる

ライブラリごとに、[tools/compat/cases](../../tools/compat/cases)に小さなプログラムがあります。どれも、[`tuitkinter.testing`](python.md#画面なしでのテスト試験的)でメモリ上の画面を操作する確認を持っています。[tools/compat/run.py](../../tools/compat/run.py)が、それぞれを別のプロセスで動かして表を出します。[tools/compat_docker.sh](../../tools/compat_docker.sh)は、これをコンテナの中で動かします。ライブラリはコンテナの中でPyPIから入れるので、手元の機械には何も入りません。

```sh
tools/compat_docker.sh                          # Debian 12。画面とログはcompat-out/に出る
COMPAT_IMAGE=fedora:latest tools/compat_docker.sh
DOCKER=podman tools/compat_docker.sh
python3 -m tuitkinter --pixels 8x16 tools/compat/cases/customtkinter_demo.py   # 一つを自分で見る
```

ライブラリを足すときは、`tools/compat/cases`にファイルを置き、窓を作って返す`build()`と、`check_...(screen, window)`という関数を書きます。パッケージは`tools/compat_docker.sh`の`PACKAGES`に足します。
