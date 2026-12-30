# MetroStart

[English](README.md) · [Windows x64 版をダウンロード](https://github.com/valhalla-xz/MetroStart/releases/latest)

Windows 11 の Explorer とタスクバーを維持しながら、Windows 8.1 風の全画面スタートを使えるようにするアプリです。デスクトップアプリとパッケージアプリのピン留め、4種類のタイル、グループ、文字入力による検索に対応しています。

## 使い方

1. Releases の **MetroStart-v0.1.1-win-x64.msi** をダブルクリックします。現在のユーザーの `%LOCALAPPDATA%\Programs\MetroStart` にインストールされます。対象は Windows 11 x64 と .NET Framework 4.8.1 です。ファイルは未署名です。
2. Windows のスタートメニューから **MetroStart** を開きます。旧版が常駐している場合は先に終了してください。旧版の自動起動を登録済みの場合は元のフォルダーから解除してから切り替えてください。
3. 下矢印でアプリ一覧を開きます。右クリックでピン留め、サイズ、ライブ更新を変更できます。ドラッグで移動し、グループ見出しをクリックして名前を変更します。
4. **Esc** で非表示、**Ctrl+Alt+M** で開閉します。終了するには右クリックして **Exit MetroStart** を選びます。

## Windows との統合（任意）

右クリックして **Use Windows key and Start button** を有効にすると、そのセッションで統合を試せます。Win+E、Win+R、Win+D を維持する設計です。Windows の更新やタスクバーの変更によってボタンの検出に影響が出る場合があります。

「スタート → すべてのアプリ → MetroStart」から **MetroStart - Enable startup** を選ぶと自動起動します。管理者ウィンドウにも対応させる場合は **MetroStart - Enable startup with input helper** を選び、同じアカウントで UAC を承認します。**MetroStart - Enable Windows key** は今回のセッションだけ有効です。

削除前に、自動起動を登録した場合は **MetroStart - Disable startup**、続いて **MetroStart - Exit** を選びます。「設定 → アプリ → インストールされているアプリ」から削除してください。MSI の削除だけでは任意登録のタスクや補助 EXE が残ります。

同じアカウントの通常または管理者 PowerShell からもインストール先で設定できます。

- `.\Startup.ps1 Enable` で本体を通常権限のログオンタスクに登録します。
- `.\Startup.ps1 Enable -WithInput` は、管理者ウィンドウの操作中にも入力を受けるため、補助 EXE を Program Files に配置し、管理者権限のタスクを追加します。同じ管理者アカウントで UAC を承認してください。補助 EXE はキーボードとマウスの低レベルフックを使用します。本体と通常のアプリ起動は一般権限のままです。

再ログオン後、補助 EXE も登録した場合は `.\CheckStartup.ps1` で確認できます。移動・削除前に `.\Startup.ps1 Disable`、続いて `.\MetroStart.exe /exit` を実行します。補助 EXE の削除には UAC の承認が必要です。

## データと制限

- 配布版の操作画面は英語です。アプリ名は Windows の表示に従います。天気は Open-Meteo の国内6都市（摂氏・日本時間）、記事と画像は Yahoo!ニュースの日本語配信を使用します。ライブ更新で外部通信が発生します。
- メールは IMAP/SMTP の手動設定に対応しています。Google と Microsoft の配布用 OAuth 登録情報は同梱していません。ライブタイルには差出人や件名が表示されます。
- 設定、下書き、キャッシュ、起動時間のログは `%LOCALAPPDATA%\MetroStart` に残ります。削除前にバックアップしてください。配置だけ初期化する場合は本体終了後に layout.txt を退避します。
- 起動直後はアプリ一覧の取得より入力処理を優先します。読み込み中は一時的に配置編集ができません。セキュアデスクトップでは統合は動作しません。

## ビルドとテスト

Visual Studio の「C++ によるデスクトップ開発」、Windows SDK、.NET SDK、.NET Framework 4.8.1 ターゲットパックを用意し、新しく取得したソースで `build.cmd` を実行します。NuGet はロック済みの依存関係を復元します。本体は C++17、Win32、GDI+、自作アプリは C# と WPF です。

`build-ui-check.cmd` に続いて `.\CheckCandidate.ps1` を実行すると入力と起動を分離環境で検証できます。天気キャッシュは `.\MetroApps.exe weather-test`、ローカルの模擬メール通信は `.\MetroApps.exe mail-test` で確認できます。

[MIT ライセンス](LICENSE)。依存ライブラリには各配布元のライセンスが適用されます。Microsoft 非公式の独立プロジェクトです。
