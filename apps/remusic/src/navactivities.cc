// Navigation endpoints reachable from the local home: 最近播放 / 下载管理 /
// 歌单. Recent shows the play-history tail from the playback service;
// Down/Playlist are honest offline placeholders until their stores land.
#include <cdroid.h>
#include <R.h>
#include <text/String.h>
#include <core/activityfactory.h>
#include <fragment/fragmentactivity.h>
#include <widget/adapter.h>
#include <widget/edittext.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <widget/listview.h>
#include <widget/textview.h>

#include "mediaplaybackservice.h"
#include "downloadmanager.h"
#include "sildingfinish.h"
#include "musicplayer.h"
#include "musicprovider.h"
#include "themestore.h"
#include "playliststore.h"

using namespace cdroid;
using namespace remusic;

namespace {

class HeaderActivity : public FragmentActivity {
public:
    HeaderActivity(const char* title) : FragmentActivity(0, 0, -1, -1), mTitle(title) {}

    void onCreate(Bundle* savedInstanceState) override {
        FragmentActivity::onCreate(savedInstanceState);
        setBackgroundColor(0xFFF2F2F2);
        auto* root = new LinearLayout(getContext());
        root->setOrientation(LinearLayout::VERTICAL);
        auto* header = new TextView(getContext());
        header->setText(mTitle);
        header->setTextSize(22);
        header->setTextColor(0xFFFFFFFF);
        header->setGravity(Gravity::CENTER_VERTICAL);
        header->setBackgroundColor(ThemeStore::get().accent());
        header->setPadding(20, 16, 20, 16);
        header->setClickable(true);
        header->setOnClickListener([this](View&) { close(); });
        root->addView(header, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 56));
        mList = new ListView(getContext());
        root->addView(mList, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
        // SildingFinishLayout wraps the page: swipe right to finish, like
        // the original's detail screens.
        auto* silding = new SildingFinishLayout(getContext());
        silding->addView(root, new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
        silding->setOnSildingFinishListener([this] { close(); });
        addView(silding, new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
        onContentReady();
    }

protected:
    virtual void onContentReady() {}
    ListView* mList = nullptr;

private:
    const char* mTitle;
};

class RecentActivity : public HeaderActivity {
public:
    RecentActivity() : HeaderActivity("最近播放") {}

    void onContentReady() override {
        auto* menu = mList;
        // TopTracksLoader.recentSongs: most-recently-played ids from the
        // store, resolved through the provider.
        mSongs.clear();
        for (long id : MediaPlaybackService::recentSongIds()) {
            if (const auto* info = MusicProvider::get().find(id)) mSongs.push_back(*info);
        }
        std::vector<std::string> rows;
        for (auto& s : mSongs) rows.push_back(s.artist + " - " + s.musicName);
        if (rows.empty()) rows.push_back("暂无播放记录");
        auto* adapter = new ArrayAdapter<std::string>(
                getContext(), R::layout::design_drawer_item, 0);
        adapter->addAll(rows);
        menu->setAdapter(adapter);
        menu->setOnItemClickListener([this](AdapterView&, View&, int position, long) {
            if (position >= (int)mSongs.size()) return;
            std::map<long, MusicInfo> infos;
            std::vector<long> list;
            for (auto& s : mSongs) { infos[s.songId] = s; list.push_back(s.songId); }
            MusicPlayer::playAll(infos, list, position, false);
        });
    }
    std::vector<MusicInfo> mSongs;
};
REGISTER_ACTIVITY(RecentActivity);

class DownActivity : public HeaderActivity {
public:
    DownActivity() : HeaderActivity("下载管理") {}
    void onContentReady() override {
        bindList();
#ifdef REMUSIC_ONLINE
        DownloadManager::get().addListener(this, [this] { bindList(); });
#endif
    }
    void onDestroy() override {
#ifdef REMUSIC_ONLINE
        DownloadManager::get().removeListener(this);
#endif
        HeaderActivity::onDestroy();
    }
private:
    // DownMusicFragment's list, string rows: "[status/percent] name".
    void bindList() {
        std::vector<std::string> rows;
#ifdef REMUSIC_ONLINE
        for (const auto& t : DownloadManager::get().tasks()) {
            const char* st = t.status == DownloadManager::DONE ? "完成"
                    : t.status == DownloadManager::FAILED ? "失败"
                    : t.status == DownloadManager::RUNNING ? "下载中" : "排队";
            char info[48];
            if (t.status == DownloadManager::RUNNING && t.total > 0)
                snprintf(info, sizeof(info), "%.0f%%", 100.0 * t.done / t.total);
            else if (t.status == DownloadManager::RUNNING)
                snprintf(info, sizeof(info), "%.1fMB", t.done / 1048576.0);
            else
                snprintf(info, sizeof(info), "%s", st);
            rows.push_back(std::string("[") + info + "] " + t.name);
        }
        if (rows.empty())
            rows.push_back("在线页播放的曲目,点播放页的下载箭头加入下载");
#endif
        auto* adapter = new ArrayAdapter<std::string>(
                getContext(), R::layout::design_drawer_item, 0);
        adapter->addAll(rows);
        mList->setAdapter(adapter);
    }
};
REGISTER_ACTIVITY(DownActivity);

// PlaylistActivity serves three shapes of the original flow:
//  - playlist detail (extra "playlist" = name): the playlist's songs, tap to play
//  - NEW_PLAYLIST action: the AddPlaylistDialog (name input)
//  - ADD_TO action + extra "songId": PlaylistSelectActivity (pick a target list)
// PlaylistManagerActivity: rename/delete playlists. Rows list every
// playlist; a tap opens the row's actions (重命名 with an input dialog,
// 删除 with the same confirm UX).
class PlaylistManagerActivity : public HeaderActivity {
public:
    PlaylistManagerActivity() : HeaderActivity("歌单管理") {}
    void onContentReady() override {
        bind();
    }
private:
    void bind() {
        auto lists = PlaylistStore::get().getPlaylists();
        std::vector<std::string> rows;
        for (auto& pl : lists) rows.push_back(pl.name + "  (" + std::to_string(pl.songIds.size()) + "首)");
        if (rows.empty()) rows.push_back("还没有歌单");
        auto* adapter = new ArrayAdapter<std::string>(
                getContext(), R::layout::design_drawer_item, 0);
        adapter->addAll(rows);
        mList->setAdapter(adapter);
        mList->setOnItemClickListener([this, lists](AdapterView&, View&, int position, long) {
            if (position >= (int) lists.size()) return;
            showActions(lists[position].name);
        });
    }

    void showActions(const std::string& name) {
        auto* wrap = new FrameLayout(getContext());
        wrap->setBackgroundColor(0x88000000u);
        wrap->setOnClickListener([wrap](View&) {
            if (wrap->getParent() != nullptr)
                ((ViewGroup*) wrap->getParent())->removeView(wrap);
        });
        auto* panel = new LinearLayout(getContext());
        panel->setOrientation(LinearLayout::VERTICAL);
        panel->setBackgroundColor(0xFFF5F5F5u);
        auto addRow = [this, panel, name, wrap](const char* label, auto fn) {
            auto* row = new TextView(getContext());
            row->setText(label);
            row->setTextSize(17);
            row->setTextColor(0xFF333333);
            row->setPadding(28, 18, 28, 18);
            row->setClickable(true);
            row->setOnClickListener([fn, wrap, name](View&) {
                fn(name);
                if (wrap->getParent() != nullptr)
                    ((ViewGroup*) wrap->getParent())->removeView(wrap);
            });
            panel->addView(row, new LinearLayout::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT, 58));
        };
        addRow("重命名", [this](const std::string& name) { showRename(name); });
        addRow("删除歌单", [this](const std::string& name) {
            PlaylistStore::get().deletePlaylist(name);
            bind();
        });
        wrap->addView(panel, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT, Gravity::BOTTOM));
        addView(wrap, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));
    }

    // Same single-entry panel shape as AddPlaylistDialog, pre-filled.
    void showRename(const std::string& name) {
        auto* panel = new LinearLayout(getContext());
        panel->setOrientation(LinearLayout::VERTICAL);
        panel->setBackgroundColor(0xFFFFFFFFu);
        auto* title = new TextView(getContext());
        title->setText("重命名歌单");
        title->setTextSize(20);
        title->setTextColor(0xFF333333);
        title->setPadding(24, 20, 24, 12);
        auto* input = new EditText(getContext());
        input->setText(name);
        input->setPadding(24, 8, 24, 16);
        auto* ok = new TextView(getContext());
        ok->setText("确定");
        ok->setTextSize(18);
        ok->setTextColor(ThemeStore::get().accent());
        ok->setGravity(Gravity::CENTER);
        ok->setPadding(24, 16, 24, 16);
        ok->setOnClickListener([this, input, name](View&) {
            String* value = input->getText().toString();
            const std::string to = value ? value->toUTF8() : std::string();
            delete value;
            if (!to.empty() && to != name)
                PlaylistStore::get().renamePlaylist(name, to);
            bind();
        });
        panel->addView(title, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 64));
        panel->addView(input, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 96));
        panel->addView(ok, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 64));
        auto* wrap = new FrameLayout(getContext());
        wrap->setBackgroundColor(0x88000000u);
        wrap->addView(panel, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT, Gravity::CENTER));
        addView(wrap, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));
    }
};
REGISTER_ACTIVITY(PlaylistManagerActivity);

class PlaylistActivity : public HeaderActivity {
public:
    PlaylistActivity() : HeaderActivity("歌单") {}

    void onContentReady() override {
        // HeaderActivity::onCreate (already run) invokes onContentReady, so
        // the intent is only safe to read here — a subclass onCreate body
        // would run too late.
        mAction = getIntent().getAction();
        mPlaylist = getIntent().getStringExtra("playlist");
        mSongId = getIntent().getLongExtra("songId", -1);
        if (mAction == "com.wm.remusic.action.NEW_PLAYLIST") {
            mList->setVisibility(View::GONE);
            showNewPlaylistDialog();
            return;
        }
        if (mAction == "com.wm.remusic.action.ADD_TO") {
            bindPlaylistPicker(mSongId);
            return;
        }
        // detail: the playlist's songs, resolved through the provider.
        mSongs.clear();
        for (const auto& pl : PlaylistStore::get().getPlaylists()) {
            if (pl.name != mPlaylist) continue;
            for (long id : pl.songIds)
                if (const auto* info = MusicProvider::get().find(id)) mSongs.push_back(*info);
            break;
        }
        std::vector<std::string> rows;
        for (auto& s : mSongs) rows.push_back(s.artist + " - " + s.musicName);
        if (rows.empty()) rows.push_back(mPlaylist.empty() ? "暂无歌单" : "歌单为空,去单曲页加歌");
        auto* adapter = new ArrayAdapter<std::string>(
                getContext(), R::layout::design_drawer_item, 0);
        adapter->addAll(rows);
        mList->setAdapter(adapter);
        mList->setOnItemClickListener([this](AdapterView&, View&, int position, long) {
            if (position >= (int)mSongs.size()) return;
            std::map<long, MusicInfo> infos;
            std::vector<long> list;
            for (auto& s : mSongs) { infos[s.songId] = s; list.push_back(s.songId); }
            MusicPlayer::playAll(infos, list, position, false);
        });
    }

private:

    void bindPlaylistPicker(long songId) {
        std::vector<std::string> rows;
        auto lists = PlaylistStore::get().getPlaylists();
        for (auto& pl : lists) rows.push_back(pl.name + " (" + std::to_string(pl.songIds.size()) + "首)");
        rows.push_back("+ 新建歌单");
        auto* adapter = new ArrayAdapter<std::string>(
                getContext(), R::layout::design_drawer_item, 0);
        adapter->addAll(rows);
        mList->setAdapter(adapter);
        mList->setOnItemClickListener([this, lists, songId](AdapterView&, View&, int position, long) {
            if (position < (int)lists.size()) {
                PlaylistStore::get().addSong(lists[position].name, songId);
            } else {
                showNewPlaylistDialog([this, songId](const std::string& name) {
                    PlaylistStore::get().addSong(name, songId);
                });
                return;
            }
            close();
        });
    }

    void showNewPlaylistDialog(std::function<void(const std::string&)> onDone = nullptr) {
        // AddPlaylistDialog, lean: a titled single-entry panel on this window.
        auto* panel = new LinearLayout(getContext());
        panel->setOrientation(LinearLayout::VERTICAL);
        panel->setBackgroundColor(0xFFFFFFFFu);
        auto* title = new TextView(getContext());
        title->setText("新建歌单");
        title->setTextSize(20);
        title->setTextColor(0xFF333333);
        title->setPadding(24, 20, 24, 12);
        auto* input = new EditText(getContext());
        input->setText("新建歌单" + std::to_string(PlaylistStore::get().getPlaylists().size() + 1));
        input->setPadding(24, 8, 24, 16);
        auto* ok = new TextView(getContext());
        ok->setText("创建");
        ok->setTextSize(18);
        ok->setTextColor(ThemeStore::get().accent());
        ok->setGravity(Gravity::CENTER);
        ok->setPadding(24, 16, 24, 16);
        ok->setOnClickListener([this, input, onDone](View&) {
            String* value = input->getText().toString();
            const std::string name = value ? value->toUTF8() : std::string();
            delete value;
            PlaylistStore::get().createPlaylist(name);
            if (onDone) onDone(name);
            else close();
        });
        panel->addView(title, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 64));
        panel->addView(input, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 96));
        panel->addView(ok, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 64));
        auto* wrap = new FrameLayout(getContext());
        wrap->setBackgroundColor(0x88000000u);
        wrap->setOnClickListener([this](View&) { close(); });
        wrap->addView(panel, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::WRAP_CONTENT,
                Gravity::CENTER));
        addView(wrap, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
    }

    std::string mAction;
    std::string mPlaylist;
    long mSongId = -1;
    std::vector<MusicInfo> mSongs;
};
REGISTER_ACTIVITY(PlaylistActivity);

} // namespace
