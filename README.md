# WADFS Windows Media Transport for foobar2000

Windows の SMTC に foobar2000 の曲名、アーティスト名、アルバム名、再生状態、曲長と再生位置を公開する独立コンポーネントです。WADFS などの表示アプリは Windows の GSMTC を通じて値を読み取れます。タグの文字列を UTF-8 から UTF-16 に変換し、再生位置は秒未満を維持します。停止時はセッションを消し、再生中とシーク・一時停止・再開時にタイムラインを更新します。

Windows 側からの再生、一時停止、停止、前後の曲への移動、シークにも対応します。SMTC に書き込む別の foobar2000 コンポーネントを使っている場合は、テスト中はそちらを無効にしてください。

## ビルド

[公式 foobar2000 SDK](https://www.foobar2000.org/SDK) の 2025-03-07 版を展開します。Visual Studio 2022 の Developer PowerShell で、C++ デスクトップ開発ツールと Windows 10/11 SDK が使える状態で実行します。

```powershell
.\build.ps1 -SdkRoot C:\path\to\foobar2000-sdk -Platform x64
```

32ビット版の foobar2000 には `-Platform Win32` を使います。出力は `dist/<Platform>/foo_wadfs_smtc.fb2k-component` です。foobar2000 の **Preferences → Components → Install** から読み込み、再起動します。

確認には、アルバム名をタグに持つローカル音源を再生します。表示アプリのアルバム名と曲長が出ること、一時停止で位置が止まること、シーク直後に位置が変わることを確認します。コンポーネントの初期化・公開時のエラーは foobar2000 の Console に出ます。

## ソース

Windows の [SMTC API](https://learn.microsoft.com/en-us/windows/win32/api/systemmediatransportcontrolsinterop/nf-systemmediatransportcontrolsinterop-isystemmediatransportcontrolsinterop-getforwindow) と公式 foobar2000 SDK を使用した実装です。SDK と表示アプリはコンポーネントに同梱しません。
