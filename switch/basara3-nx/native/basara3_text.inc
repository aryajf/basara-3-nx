// The words of the port's own screens in every language offered. The game itself
// stays Japanese. tools/make-assets.py reads this file too: every character in
// it gets a glyph in the menus' fonts, so a new text needs nothing else.
#pragma once

#include <initializer_list>
#include <string>

namespace b3text {

constexpr int kLanguages = 4;  // English (the default), Indonesian, Japanese, Russian
constexpr const char* kCodes[kLanguages] = {"en", "id", "ja", "ru"};  // (settings.ini)
constexpr const char* kNames[kLanguages] = {"English", "Indonesia", "日本語", "Русский"};

// {0}, {1}...: filled in by Fill
#define B3_TEXTS(X) \
    X(TabGame, "Game", "Game", "ゲーム", "Игра") \
    X(TabGraphics, "Graphics", "Grafis", "画質", "Графика") \
    X(TabControllers, "Controllers", "Kontroler", "操作", "Управление") \
    X(TabCheats, "Cheats", "Cheat", "チート", "Читы") \
    X(TabLanguage, "Languages", "Bahasa", "言語", "Язык") \
    X(Settings, "Settings", "Pengaturan", "設定", "Настройки") \
    X(PortMenu, "Port Menu", "Menu Port", "移植版メニュー", "Меню порта") \
    X(On, "On", "Hidup", "オン", "Вкл.") \
    X(Off, "Off", "Mati", "オフ", "Выкл.") \
    X(Normal, "Normal", "Normal", "ノーマル", "Обычная") \
    X(Inverted, "Inverted", "Terbalik", "リバース", "Инверсия") \
    X(Selected, "Selected", "Dipilih", "選択中", "Выбран") \
    X(Back, "Back", "Kembali", "戻る", "Назад") \
    X(Close, "Close", "Tutup", "閉じる", "Закрыть") \
    X(Fps, "Show FPS", "Tampilkan FPS", "FPSを表示", "Показывать FPS") \
    X(Music, "Menu music", "Musik menu", "メニューの音楽", "Музыка в меню") \
    X(Dynamic, "Dynamic resolution", "Resolusi dinamis", "動的解像度", "Динам. разрешение") \
    X(Handheld, "Handheld resolution", "Resolusi handheld", "携帯モードの解像度", "Портативный режим") \
    X(Docked, "Docked resolution", "Resolusi docked", "TVモードの解像度", "Режим ТВ") \
    X(Rumble, "Rumble", "Getaran", "振動", "Вибрация") \
    X(Strength, "Rumble strength", "Kekuatan getaran", "振動の強さ", "Сила вибрации") \
    X(CameraX, "Camera left-right", "Kamera kiri-kanan", "カメラ左右", "Камера: влево-вправо") \
    X(CameraY, "Camera up-down", "Kamera atas-bawah", "カメラ上下", "Камера: вверх-вниз") \
    X(Health, "Infinite health", "Nyawa tidak berkurang", "体力が減らない", "Здоровье не убывает") \
    X(Basara, "Full Basara gauge", "Gauge Basara penuh", "バサラゲージ満タン", "Полная шкала Басары") \
    X(Drive, "Full Sengoku Drive", "Sengoku Drive penuh", "戦極ドライブ満タン", "Полный Sengoku Drive") \
    X(OneHit, "One-hit kills", "Sekali pukul kalah", "一撃で撃破", "Победа одним ударом") \
    X(Money, "Money x10", "Uang x10", "お金10倍", "Деньги x10") \
    X(NoteMusic, "The music of the port's start menu, not the game's.", \
      "Musik di menu awal port, bukan musik game.", \
      "移植版スタートメニューの音楽です。ゲームの音楽は変わりません。", \
      "Музыка стартового меню порта, а не самой игры.") \
    X(NoteDynamic, "On: drops below the resolution chosen here for a moment when the GPU is overloaded.", \
      "Hidup: resolusi turun sebentar dari pilihan di bawah saat GPU kewalahan.", \
      "オン：GPUの負荷が高いとき、解像度を一時的に下げます。", \
      "Вкл.: при перегрузке GPU разрешение ненадолго снижается.") \
    X(NoteHandheld, "Used in handheld mode (720p screen).", "Dipakai saat Switch di tangan (layar 720p).", \
      "携帯モードで使います（画面は720p）。", "Для портативного режима (экран 720p).") \
    X(NoteDocked, "Used in the dock (1080p TV).", "Dipakai saat Switch di dock (TV 1080p).", \
      "TVモードで使います（テレビは1080p）。", "Для док-станции (ТВ 1080p).") \
    X(NoteHealth, "Enemy attacks take no health from the players.", "Serangan musuh tidak mengurangi nyawa pemain.", \
      "敵の攻撃を受けてもプレイヤーの体力が減りません。", "Атаки врагов не отнимают здоровье игроков.") \
    X(NoteGauge, "Fills up again about a second after use.", "Terisi lagi sekitar satu detik setelah dipakai.", \
      "使ってから約1秒で満タンに戻ります。", "Снова заполняется примерно через секунду после использования.") \
    X(NoteOneHit, "Officers the story does not let fall yet still stand.", \
      "Perwira yang menurut cerita belum boleh kalah tetap bertahan.", \
      "ストーリー上まだ倒せない武将は倒れません。", \
      "Офицеры, которые по сюжету ещё не должны пасть, устоят.") \
    X(NoteMoney, "Money earned counts ten times, and is kept in the save.", \
      "Uang yang didapat dikali 10 dan ikut tersimpan di save.", \
      "手に入るお金が10倍になり、セーブデータにも残ります。", \
      "Полученные деньги умножаются на 10 и остаются в сохранении.") \
    X(NoteLanguage, "The port's menus only: the game itself stays Japanese.", \
      "Hanya untuk menu port: game-nya sendiri tetap berbahasa Jepang.", \
      "移植版のメニューだけに適用されます。ゲーム本編は日本語のままです。", \
      "Только меню порта: сама игра остаётся на японском.") \
    X(NoteStart, "In the game: press + and - together for this menu.", \
      "Di dalam game: tekan + dan - bersamaan untuk menu ini.", \
      "ゲーム中は＋と－を同時に押すとこのメニューが開きます。", \
      "В игре это меню открывается одновременным нажатием + и -.") \
    X(NoteRunning, "L/R: change tab. The game keeps running behind this menu.", \
      "L/R: pindah tab. Game tetap berjalan di belakang menu ini.", \
      "L/R：タブ切替。このメニューの間もゲームは進みます。", \
      "L/R: вкладки. Игра продолжается, пока открыто меню.") \
    X(Keys, "L/R: tab   Up/Down: select   Left/Right: change   B: back", \
      "L/R: tab   Atas/Bawah: pilih   Kiri/Kanan: ubah   B: kembali", \
      "L/R：タブ   上下：選択   左右：変更   B：戻る", \
      "L/R: вкладка   Крестовина: выбор   A: изменить   B: назад") \
    X(Update, "Update game", "Update game", "ゲームの更新", "Обновление") \
    X(KeysAvailable, "A: install    B: not now", "A: pasang    B: nanti saja", "A：インストール    B：あとで", \
      "A: установить    B: позже") \
    X(KeysInstalled, "A: restart the game", "A: muat ulang game", "A：ゲームを再起動", "A: перезапустить игру") \
    X(KeysBack, "B: back", "B: kembali", "B：戻る", "B: назад") \
    X(NoNetwork, "The network would not start. Check that Wi-Fi is on, then try again.", \
      "Jaringan tidak bisa dimulai. Pastikan WiFi menyala, lalu coba lagi.", \
      "ネットワークを開始できません。Wi-Fiを確認して、もう一度お試しください。", \
      "Не удалось запустить сеть. Проверьте Wi-Fi и попробуйте снова.") \
    X(NoGitHub, "Could not reach GitHub. Check that Wi-Fi is on.\n({0})", \
      "Tidak bisa terhubung ke GitHub. Pastikan WiFi menyala.\n({0})", \
      "GitHubに接続できません。Wi-Fiを確認してください。\n({0})", \
      "Нет связи с GitHub. Проверьте Wi-Fi.\n({0})") \
    X(BadToken, "GitHub refused the token (wrong or expired). Renew the token in update.ini.", \
      "Token ditolak GitHub (salah atau sudah kedaluwarsa). Perbarui token di update.ini.", \
      "GitHubがトークンを拒否しました（誤りか期限切れ）。update.iniのトークンを更新してください。", \
      "GitHub отклонил токен (неверен или истёк). Обновите токен в update.ini.") \
    X(NeedToken, "No release found. If the repository is private, put a GitHub token in sdmc:/switch/basara3-nx/update.ini", \
      "Release tidak ditemukan. Kalau repo-nya private, isi token GitHub di sdmc:/switch/basara3-nx/update.ini", \
      "リリースが見つかりません。非公開リポジトリの場合は sdmc:/switch/basara3-nx/update.ini にGitHubトークンを入れてください。", \
      "Релиз не найден. Если репозиторий закрытый, укажите токен GitHub в sdmc:/switch/basara3-nx/update.ini") \
    X(NoRelease, "No release in {0} yet, or the token has no access to it.", \
      "Belum ada release di {0}, atau token tidak diberi akses ke repo itu.", \
      "{0} にリリースがないか、トークンに権限がありません。", \
      "В {0} ещё нет релизов, или у токена нет доступа.") \
    X(HttpError, "GitHub answered HTTP {0}. Try again later.", "GitHub menjawab HTTP {0}. Coba lagi nanti.", \
      "GitHubの応答：HTTP {0}。あとでもう一度お試しください。", "GitHub ответил HTTP {0}. Попробуйте позже.") \
    X(BadAnswer, "GitHub's answer could not be read.", "Jawaban GitHub tidak bisa dibaca.", \
      "GitHubの応答を読み取れません。", "Не удалось прочитать ответ GitHub.") \
    X(UpToDate, "Up to date: v{0} (newest release {1}).", "Sudah versi terbaru: v{0} (release terbaru {1}).", \
      "最新版です：v{0}（最新リリース {1}）。", "Установлена последняя версия: v{0} (последний релиз {1}).") \
    X(NoNro, "Release {0} has no .nro file.", "Release {0} tidak berisi file .nro.", \
      "リリース {0} に .nro ファイルがありません。", "В релизе {0} нет файла .nro.") \
    X(Available, "New version: {0} (installed: v{1}), {2} MB.\nInstall it now?", \
      "Versi baru tersedia: {0} (terpasang v{1}), {2} MB.\nPasang sekarang?", \
      "新しいバージョン：{0}（現在 v{1}）、{2} MB。\n今すぐインストールしますか？", \
      "Новая версия: {0} (установлена v{1}), {2} МБ.\nУстановить сейчас?") \
    X(Checking, "Looking for the newest version...", "Memeriksa versi terbaru...", "最新版を確認しています...", \
      "Проверка новой версии...") \
    X(StillChecking, "The last check is still waiting for the network. Try again in a moment.", \
      "Pemeriksaan sebelumnya masih menunggu jaringan. Coba lagi sebentar lagi.", \
      "前回の確認がまだ終わっていません。少し待ってからお試しください。", \
      "Прошлая проверка ещё ждёт сеть. Попробуйте чуть позже.") \
    X(Preparing, "Preparing the download...", "Menyiapkan unduhan...", "ダウンロードを準備しています...", \
      "Подготовка загрузки...") \
    X(StillBusy, "The network is still busy. Try again in a moment.", "Jaringan masih sibuk. Coba lagi sebentar lagi.", \
      "ネットワークが使用中です。少し待ってからお試しください。", "Сеть ещё занята. Попробуйте чуть позже.") \
    X(Downloading, "Downloading {0}... Do not turn off the Switch.", "Mengunduh {0}... Jangan matikan Switch.", \
      "{0} をダウンロード中... 電源を切らないでください。", "Загрузка {0}... Не выключайте Switch.") \
    X(Installed, "Version {0} is installed.", "Versi {0} terpasang.", "バージョン {0} をインストールしました。", \
      "Версия {0} установлена.") \
    X(UpdateFailed, "Update failed: {0}.\nThe old version stays.", "Update gagal: {0}.\nVersi lama tetap dipakai.", \
      "更新に失敗しました：{0}。\n元のバージョンのままです。", "Ошибка обновления: {0}.\nСтарая версия сохранена.") \
    X(NoWrite, "Could not write to the SD card.", "Tidak bisa menulis ke kartu SD.", "SDカードに書き込めません。", \
      "Не удалось записать на SD-карту.") \
    X(WhyDownload, "the download failed (HTTP {0} {1})", "unduhan gagal (HTTP {0} {1})", \
      "ダウンロード失敗（HTTP {0} {1}）", "сбой загрузки (HTTP {0} {1})") \
    X(WhyFull, "SD card full?", "kartu SD penuh?", "SDカードの空き不足？", "SD-карта заполнена?") \
    X(WhyOpen, "the download cannot be opened", "file unduhan tidak bisa dibuka", "ファイルを開けません", \
      "файл не открывается") \
    X(WhySize, "the file size differs", "ukuran file tidak sama", "ファイルサイズの不一致", "размер файла не совпадает") \
    X(WhyNro, "not an NRO file", "bukan file NRO", "NROファイルではありません", "это не файл NRO") \
    X(WhySum, "the checksum differs", "checksum tidak sama", "チェックサムの不一致", "контрольная сумма не совпадает") \
    X(WhyOld, "the old NRO cannot be moved", "NRO lama tidak bisa dipindahkan", "古いNROを移動できません", \
      "не удалось переместить старый NRO") \
    X(WhyNew, "the new NRO cannot be put in place", "NRO baru tidak bisa dipasang", "新しいNROを配置できません", \
      "не удалось установить новый NRO")

enum class Id {
#define B3_ID(name, ...) name,
    B3_TEXTS(B3_ID)
#undef B3_ID
    kCount
};

constexpr const char* kTexts[][kLanguages] = {
#define B3_ROW(name, ...) {__VA_ARGS__},
    B3_TEXTS(B3_ROW)
#undef B3_ROW
};

constexpr const char* Of(Id id, int language) {
    return kTexts[static_cast<int>(id)][language >= 0 && language < kLanguages ? language : 0];
}

// the language of settings.ini's code; English for none or an unknown one
inline int Language(const std::string& code) {
    for (int i = 0; i < kLanguages; ++i) {
        if (code == kCodes[i]) {
            return i;
        }
    }
    return 0;
}

inline std::string Fill(const std::string& text, std::initializer_list<std::string> with) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const size_t which = i + 2 < text.size() && text[i] == '{' && text[i + 2] == '}'
                                 ? static_cast<size_t>(text[i + 1] - '0')
                                 : with.size();
        if (which < with.size()) {
            out += *(with.begin() + which);
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

}  // namespace b3text
