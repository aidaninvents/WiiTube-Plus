#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gccore.h>
#include "menu/menu_youtube.h"
#include "menu/menu.h"
#include "menu/menu_internal.h"
#include "look/look.h"
#include "look/look_roles.h"
#include "utils/wiitube_plus.h"
#include "utils/http.h"
#include "main/wiimc.h"
#include "settings/settings.h"
#include "input.h"

extern int LoadNewFile();

#define YT_CARDS_PER_PAGE 6
#define YT_MAX_CARDS      18

static void ytp_build_btn(GuiButton *btn, LookBox *bg, LookBox *bgOver, GuiText *lbl,
                          int x, int y, int w, int h, GuiTrigger *trig)
{
    bg->SetSize(w, h);
    bgOver->SetSize(w, h);
    bgOver->SetRing(look.ring, LOOK_RING);
    btn->SetSize(w, h);
    btn->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
    btn->SetPosition(x, y);
    btn->SetImage(bg);
    btn->SetImageOver(bgOver);
    btn->SetLabel(lbl);
    btn->SetTrigger(trig);
    btn->SetEffectGrow();
}

/* Draws a theme-aware Loading overlay directly on top of the current screen
 * without ever exposing the underlying WiiMC+ Online Media list. */
static void ytp_show_loading(GuiWindow *win, LookBox *box, GuiText *txt, const char *msg)
{
    if (!win || !box || !txt) return;
    SuspendGui();
    txt->SetText(msg ? msg : "Loading...");
    win->Append(box);
    win->Append(txt);
    ResumeGui();
}

static void ytp_hide_loading(GuiWindow *win, LookBox *box, GuiText *txt)
{
    if (!win || !box || !txt) return;
    SuspendGui();
    win->Remove(txt);
    win->Remove(box);
    ResumeGui();
}

static void ytp_load_feed(int railIdx, const char *searchQuery, WTPVideoCard *cards,
                          int *cardCount, char *heading, size_t headingCap)
{
    const char *q = "trending";
    if (railIdx == 0) { q = "recommended"; snprintf(heading, headingCap, "Recommended"); }
    else if (railIdx == 1) { q = "trending"; snprintf(heading, headingCap, "Trending"); }
    else if (railIdx == 2) { q = "shorts"; snprintf(heading, headingCap, "Shorts"); }
    else if (railIdx == 3) { q = "music"; snprintf(heading, headingCap, "Music"); }
    else if (railIdx == 4) { q = "gaming"; snprintf(heading, headingCap, "Gaming"); }
    else if (railIdx == 5) { q = "live stream"; snprintf(heading, headingCap, "Live Now"); }
    else if (searchQuery && searchQuery[0]) {
        q = searchQuery;
        snprintf(heading, headingCap, "Search: %.40s", searchQuery);
    }

    int got = WTP_SearchCards(q, cards, YT_MAX_CARDS);
    if (railIdx == 5) {
        for (int i = 0; i < got; i++) cards[i].isLive = true;
    }
    *cardCount = got;
}

static GuiImageData *ytp_fetch_thumb(const char *videoId)
{
    if (!videoId || strlen(videoId) != 11) return NULL;
    char url[128];
    snprintf(url, sizeof(url), "http://i.ytimg.com/vi/%s/mqdefault.jpg", videoId);
    const u32 cap = 65536;
    u8 *buf = (u8 *)malloc(cap);
    if (!buf) return NULL;
    http_cancel = false;
    u32 got = http_request(url, NULL, (char *)buf, cap, true);
    GuiImageData *imgData = NULL;
    if (got > 512) {
        imgData = new GuiImageData(buf, (int)got, GX_TF_RGBA8, 160);
    }
    free(buf);
    return imgData;
}

static void ytp_show_video_info(const WTPVideoCard *card, GuiTrigger *trigB)
{
    if (!card || strlen(card->videoId) != 11) return;

    WTPVideoInfo info;
    bool ok = WTP_FetchVideoInfo(card->videoId, &info);

    SuspendGui();
    GuiWindow dlg(screenwidth, screenheight);

    LookBox dim(screenwidth + 64, screenheight + 64, (GXColor){0, 0, 0, 200}, 0);
    dim.SetPosition(-32, -32);
    dlg.Append(&dim);

    int pw = 500, ph = 340;
    int px = (screenwidth - pw) / 2;
    int py = (screenheight - ph) / 2;

    LookBox panel(pw, ph, look.popup, 12);
    panel.SetPosition(px, py);
    panel.SetRing(look.popupLine, 2);
    dlg.Append(&panel);

    const char *showTitle = (ok && info.title[0]) ? info.title : card->title;
    GuiText tTxt(showTitle, LOOK_TITLE, look.text);
    tTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
    tTxt.SetPosition(px + 20, py + 16);
    tTxt.SetMaxWidth(pw - 40);
    tTxt.SetScroll(SCROLL_HORIZONTAL);
    dlg.Append(&tTxt);

    char metaLine[200];
    snprintf(metaLine, sizeof(metaLine), "Creator: %s   |   Views: %s   |   Likes: %s",
             (ok && info.author[0]) ? info.author : "Unknown",
             (ok && info.views[0]) ? info.views : "N/A",
             (ok && info.likes[0]) ? info.likes : "N/A");
    GuiText mTxt(metaLine, LOOK_TEXT2, look.accent);
    mTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
    mTxt.SetPosition(px + 20, py + 48);
    mTxt.SetMaxWidth(pw - 40);
    mTxt.SetScroll(SCROLL_HORIZONTAL);
    dlg.Append(&mTxt);

    LookBox divLine(pw - 40, 2, look.barLine, 0);
    divLine.SetPosition(px + 20, py + 76);
    dlg.Append(&divLine);

    char descBuf[520];
    if (ok && info.description[0]) {
        snprintf(descBuf, sizeof(descBuf), "%.500s", info.description);
    } else if (!ok) {
        snprintf(descBuf, sizeof(descBuf), "Could not fetch details from proxy (%s/api/info).", WTP_GetProxyUrl());
    } else {
        snprintf(descBuf, sizeof(descBuf), "(No description)");
    }
    GuiText dTxt(descBuf, LOOK_TEXT2, look.text2);
    dTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
    dTxt.SetPosition(px + 20, py + 88);
    dTxt.SetMaxWidth(pw - 40);
    dTxt.SetWrap(true, pw - 40);
    dlg.Append(&dTxt);

    LookBox closeBg(132, 34, look.button, 8);
    LookBox closeOver(132, 34, look.sel, 8);
    GuiText closeLbl("Close (B)", LOOK_TEXT2, look.text);
    GuiButton closeBtn(132, 34);
    ytp_build_btn(&closeBtn, &closeBg, &closeOver, &closeLbl, px + (pw - 132) / 2, py + ph - 48, 132, 34, trigA);
    closeBtn.SetTrigger(trigB);
    dlg.Append(&closeBtn);

    mainWindow->Append(&dlg);
    ResumeGui();

    while (!ExitRequested && !ShutdownRequested) {
        usleep(THREAD_SLEEP);
        if (closeBtn.GetState() == STATE_CLICKED) {
            closeBtn.ResetState();
            break;
        }
    }

    SuspendGui();
    mainWindow->Remove(&dlg);
    ResumeGui();
}

static bool ytp_play_card(const WTPVideoCard *card)
{
    if (!card || !card->videoId[0]) return false;
    WTPStreamInfo st;
    bool ok = WTP_ResolveStream(card->videoId, card->isLive, 2, &st);
    if (!ok) {
        ErrorPrompt(st.error[0] ? st.error : "Could not resolve YouTube stream.");
        return false;
    }

    snprintf(loadedFileDisplay, sizeof(loadedFileDisplay), "%s",
             st.title[0] ? st.title : (card->title[0] ? card->title : "Wii Tube+ Video"));
    strncpy(loadedFile, st.videoUrl, sizeof(loadedFile) - 1);
    loadedFile[sizeof(loadedFile) - 1] = '\0';
    strcpy(loadedDevice, "internet");
    int res = LoadNewFile();
    return (res == 1);
}

void MenuYouTube()
{
    WTPVideoCard *cards = (WTPVideoCard *)calloc(YT_MAX_CARDS, sizeof(WTPVideoCard));
    if (!cards) {
        ErrorPrompt("Out of memory opening Wii Tube+.");
        return;
    }

    /* Persistent opaque backdrop keeps WiiMC+'s Online Media screen completely hidden
     * during every transition, page change, and reload. */
    GuiWindow backdrop(screenwidth, screenheight);
    LookBox solidBg(screenwidth + 64, screenheight + 64, look.bg, 0);
    solidBg.SetPosition(-32, -32);
    backdrop.Append(&solidBg);

    LookBox initLoadBox(280, 56, look.popup, 10);
    initLoadBox.SetPosition((screenwidth - 280) / 2, (screenheight - 56) / 2);
    initLoadBox.SetRing(look.popupLine, 2);
    GuiText initLoadTxt("Loading Wii Tube+...", LOOK_TEXT, look.text);
    initLoadTxt.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
    backdrop.Append(&initLoadBox);
    backdrop.Append(&initLoadTxt);

    SuspendGui();
    mainWindow->Append(&backdrop);
    ResumeGui();

    int cardCount = 0;
    int page = 0;
    int railIdx = 0;
    int inChannel = 0;
    int chTab = 0;
    char searchBuf[128] = "";
    char heading[96] = "Recommended";
    WTPChannelInfo activeCh;
    memset(&activeCh, 0, sizeof(activeCh));

    ytp_load_feed(0, NULL, cards, &cardCount, heading, sizeof(heading));

    GuiTrigger trigB;
    trigB.SetButtonOnlyTrigger(-1, WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B, PAD_BUTTON_B, 0);

    bool exitLoop = false;
    bool needReload = false;

    /* Reusable inline loading banner */
    LookBox loadBox(290, 52, look.popup, 10);
    loadBox.SetPosition((screenwidth - 290) / 2, (screenheight - 52) / 2);
    loadBox.SetRing(look.popupLine, 2);
    GuiText loadTxt("Loading...", LOOK_TEXT, look.text);
    loadTxt.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);

    while (!exitLoop && !ExitRequested && !ShutdownRequested) {
        int totalPages = (cardCount > 0) ? ((cardCount + YT_CARDS_PER_PAGE - 1) / YT_CARDS_PER_PAGE) : 1;
        if (page >= totalPages) page = totalPages - 1;
        if (page < 0) page = 0;

        /* Fetch 16:9 thumbnails for the visible page (plain HTTP, fast in Dolphin & Wii) */
        int startIdx = page * YT_CARDS_PER_PAGE;
        GuiImageData *thumbDatas[YT_CARDS_PER_PAGE] = {0};
        for (int i = 0; i < YT_CARDS_PER_PAGE; i++) {
            int ci = startIdx + i;
            if (ci >= cardCount) break;
            if (!cards[ci].isChannel && strlen(cards[ci].videoId) == 11) {
                thumbDatas[i] = ytp_fetch_thumb(cards[ci].videoId);
            }
        }

        SuspendGui();

        GuiWindow win(screenwidth, screenheight);

        /* Theme-aware background & bars */
        LookBox bg(screenwidth + 64, screenheight + 64, look.bg, 0);
        bg.SetPosition(-32, -32);
        win.Append(&bg);

        LookBox topBar(screenwidth + 64, 54, look.bar, 0);
        topBar.SetPosition(-32, 0);
        win.Append(&topBar);

        LookBox topLine(screenwidth + 64, 2, look.barLine, 0);
        topLine.SetPosition(-32, 54);
        win.Append(&topLine);

        LookBox railBg(114, screenheight - 56, look.bar, 0);
        railBg.SetPosition(0, 56);
        win.Append(&railBg);

        /* Heading & page indicator */
        GuiText titleTxt(heading, LOOK_TITLE, look.text);
        titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
        titleTxt.SetPosition(inChannel ? 24 : 126, 62);
        titleTxt.SetMaxWidth(360);
        win.Append(&titleTxt);

        char pageStr[32];
        snprintf(pageStr, sizeof(pageStr), "Page %d / %d", page + 1, totalPages);
        GuiText pageTxt(pageStr, LOOK_TEXT2, look.text2);
        pageTxt.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
        pageTxt.SetPosition(-24, 66);
        win.Append(&pageTxt);

        /* Top bar brand + Proxy + Search + Back */
        GuiText brandTxt("Wii Tube+", LOOK_TITLE, look.accent);
        brandTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
        brandTxt.SetPosition(18, 16);
        win.Append(&brandTxt);

        LookBox proxyBg(92, 32, look.pill, 8);
        LookBox proxyOver(92, 32, look.pillOn, 8);
        GuiText proxyLbl("Proxy", LOOK_TEXT2, look.text);
        GuiButton proxyBtn(92, 32);
        ytp_build_btn(&proxyBtn, &proxyBg, &proxyOver, &proxyLbl, 276, 11, 92, 32, trigA);
        win.Append(&proxyBtn);

        LookBox searchBg(118, 32, look.pill, 8);
        LookBox searchOver(118, 32, look.pillOn, 8);
        GuiText searchLbl("Search", LOOK_TEXT2, look.text);
        GuiButton searchBtn(118, 32);
        ytp_build_btn(&searchBtn, &searchBg, &searchOver, &searchLbl, 376, 11, 118, 32, trigA);
        win.Append(&searchBtn);

        LookBox backBg(112, 32, look.button, 8);
        LookBox backOver(112, 32, look.sel, 8);
        GuiText backLbl("Back (B)", LOOK_TEXT2, look.text);
        GuiButton backBtn(112, 32);
        ytp_build_btn(&backBtn, &backBg, &backOver, &backLbl, 504, 11, 112, 32, trigA);
        backBtn.SetTrigger(&trigB);
        win.Append(&backBtn);

        /* Left rail (normal mode) or Channel Tabs (channel viewer mode) */
        const char *railNames[6] = { "Home", "Trending", "Shorts", "Music", "Gaming", "Live" };
        GuiButton *railBtns[6] = {0};
        LookBox *railBgs[6] = {0};
        LookBox *railOvers[6] = {0};
        GuiText *railLbls[6] = {0};

        const char *tabNames[4] = { "Home", "Videos", "Shorts", "Live" };
        GuiButton *tabBtns[4] = {0};
        LookBox *tabBgs[4] = {0};
        LookBox *tabOvers[4] = {0};
        GuiText *tabLbls[4] = {0};

        if (!inChannel) {
            for (int r = 0; r < 6; r++) {
                bool active = (railIdx == r);
                railBgs[r] = new LookBox(98, 36, active ? look.sel : look.row, 8);
                if (active) railBgs[r]->SetRing(look.ring, 2);
                railOvers[r] = new LookBox(98, 36, look.sel, 8);
                railLbls[r] = new GuiText(railNames[r], LOOK_TEXT2, active ? look.accent : look.text);
                railBtns[r] = new GuiButton(98, 36);
                ytp_build_btn(railBtns[r], railBgs[r], railOvers[r], railLbls[r],
                              8, 68 + r * 44, 98, 36, trigA);
                win.Append(railBtns[r]);
            }
        } else {
            for (int t = 0; t < 4; t++) {
                bool active = (chTab == t);
                tabBgs[t] = new LookBox(96, 30, active ? look.sel : look.pill, 8);
                if (active) tabBgs[t]->SetRing(look.ring, 2);
                tabOvers[t] = new LookBox(96, 30, look.pillOn, 8);
                tabLbls[t] = new GuiText(tabNames[t], LOOK_TEXT2, active ? look.accent : look.text);
                tabBtns[t] = new GuiButton(96, 30);
                ytp_build_btn(tabBtns[t], tabBgs[t], tabOvers[t], tabLbls[t],
                              24 + t * 106, 94, 96, 30, trigA);
                win.Append(tabBtns[t]);
            }
        }

        /* 3x2 video/channel card grid with 16:9 thumbnails, sliding titles & ... menu */
        int gridX = inChannel ? 24 : 126;
        int gridY = inChannel ? 134 : 94;
        int cardW = inChannel ? 188 : 158;
        int cardH = 144;
        int thumbH = 84;
        int gapX = 12;
        int gapY = 12;

        GuiButton *cardBtns[YT_CARDS_PER_PAGE] = {0};
        LookBox *cardBgs[YT_CARDS_PER_PAGE] = {0};
        LookBox *cardOvers[YT_CARDS_PER_PAGE] = {0};
        GuiImage *thumbImgs[YT_CARDS_PER_PAGE] = {0};
        GuiText *cardTitles[YT_CARDS_PER_PAGE] = {0};
        GuiText *cardBadges[YT_CARDS_PER_PAGE] = {0};
        LookBox *badgeBoxes[YT_CARDS_PER_PAGE] = {0};
        GuiButton *moreBtns[YT_CARDS_PER_PAGE] = {0};
        LookBox *moreBgs[YT_CARDS_PER_PAGE] = {0};
        LookBox *moreOvers[YT_CARDS_PER_PAGE] = {0};
        GuiText *moreLbls[YT_CARDS_PER_PAGE] = {0};

        for (int i = 0; i < YT_CARDS_PER_PAGE; i++) {
            int ci = startIdx + i;
            if (ci >= cardCount) break;
            int col = i % 3;
            int row = i / 3;
            int cx = gridX + col * (cardW + gapX);
            int cy = gridY + row * (cardH + gapY);

            cardBgs[i] = new LookBox(cardW, cardH, look.row, 10);
            cardOvers[i] = new LookBox(cardW, cardH, look.sel, 10);
            cardOvers[i]->SetRing(look.ring, LOOK_RING);

            cardBtns[i] = new GuiButton(cardW, cardH);
            cardBtns[i]->SetSize(cardW, cardH);
            cardBtns[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
            cardBtns[i]->SetPosition(cx, cy);
            cardBtns[i]->SetImage(cardBgs[i]);
            cardBtns[i]->SetImageOver(cardOvers[i]);
            cardBtns[i]->SetTrigger(trigA);
            cardBtns[i]->SetEffectGrow();
            win.Append(cardBtns[i]);

            if (thumbDatas[i] && thumbDatas[i]->GetWidth() > 0 && thumbDatas[i]->GetHeight() > 0) {
                thumbImgs[i] = new GuiImage(thumbDatas[i]);
                thumbImgs[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
                thumbImgs[i]->SetPosition(cx + 4, cy + 4);
                thumbImgs[i]->SetScaleX((float)(cardW - 8) / (float)thumbDatas[i]->GetWidth());
                thumbImgs[i]->SetScaleY((float)thumbH / (float)thumbDatas[i]->GetHeight());
                win.Append(thumbImgs[i]);
            }

            const char *badge = cards[ci].isChannel ? "CHANNEL" : (cards[ci].isLive ? "LIVE" : "VOD");
            badgeBoxes[i] = new LookBox(52, 18, cards[ci].isLive ? look.accent : look.bar, 5);
            badgeBoxes[i]->SetPosition(cx + 8, cy + 8);
            win.Append(badgeBoxes[i]);

            cardBadges[i] = new GuiText(badge, 12, cards[ci].isLive ? look.bg : look.text);
            cardBadges[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
            cardBadges[i]->SetPosition(cx + 14, cy + 10);
            win.Append(cardBadges[i]);

            if (!cards[ci].isChannel && strlen(cards[ci].videoId) == 11) {
                moreBgs[i] = new LookBox(26, 20, (GXColor){18, 18, 22, 220}, 5);
                moreOvers[i] = new LookBox(26, 20, look.sel, 5);
                moreLbls[i] = new GuiText("...", 12, look.text);
                moreBtns[i] = new GuiButton(26, 20);
                ytp_build_btn(moreBtns[i], moreBgs[i], moreOvers[i], moreLbls[i],
                              cx + cardW - 32, cy + 7, 26, 20, trigA);
                win.Append(moreBtns[i]);
            }

            cardTitles[i] = new GuiText(cards[ci].title, 13, look.text);
            cardTitles[i]->SetMaxWidth(cardW - 14);
            cardTitles[i]->SetScroll(SCROLL_HORIZONTAL);
            cardTitles[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
            cardTitles[i]->SetPosition(cx + 7, cy + thumbH + 10);
            win.Append(cardTitles[i]);
        }

        char emptyBuf[192];
        const char *lastErr = WTP_GetLastError();
        if (lastErr && lastErr[0])
            snprintf(emptyBuf, sizeof(emptyBuf), "No videos found (%s)", lastErr);
        else
            snprintf(emptyBuf, sizeof(emptyBuf), "No videos found. Press Search or pick a tab.");
        GuiText emptyTxt(emptyBuf, LOOK_TEXT2, look.text2);
        if (cardCount == 0) {
            emptyTxt.SetMaxWidth(440);
            emptyTxt.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
            emptyTxt.SetPosition(inChannel ? 0 : 40, 20);
            win.Append(&emptyTxt);
        }

        /* Pagination */
        LookBox prevBg(104, 34, look.button, 8);
        LookBox prevOver(104, 34, look.sel, 8);
        GuiText prevLbl("Prev", LOOK_TEXT2, look.text);
        GuiButton prevBtn(104, 34);
        ytp_build_btn(&prevBtn, &prevBg, &prevOver, &prevLbl, gridX, 424, 104, 34, trigA);
        if (page > 0) win.Append(&prevBtn);

        LookBox nextBg(104, 34, look.button, 8);
        LookBox nextOver(104, 34, look.sel, 8);
        GuiText nextLbl("Next", LOOK_TEXT2, look.text);
        GuiButton nextBtn(104, 34);
        ytp_build_btn(&nextBtn, &nextBg, &nextOver, &nextLbl, 512, 424, 104, 34, trigA);
        if (page + 1 < totalPages) win.Append(&nextBtn);

        mainWindow->Append(&win);
        ResumeGui();

        bool rebuild = false;
        while (!rebuild && !exitLoop && !ExitRequested && !ShutdownRequested) {
            usleep(THREAD_SLEEP);

            if (backBtn.GetState() == STATE_CLICKED) {
                backBtn.ResetState();
                if (inChannel) {
                    inChannel = 0;
                    page = 0;
                    needReload = true;
                } else {
                    exitLoop = true;
                }
                rebuild = true;
            }
            else if (proxyBtn.GetState() == STATE_CLICKED) {
                proxyBtn.ResetState();
                char pbuf[256];
                strncpy(pbuf, WTP_GetProxyUrl(), sizeof(pbuf) - 1);
                pbuf[sizeof(pbuf) - 1] = '\0';
                if (OnScreenKeyboard(pbuf, sizeof(pbuf), "Proxy URL (e.g. http://192.168.1.175:8787)")) {
                    WTP_SaveProxyConfig(pbuf);
                    page = 0;
                    ytp_show_loading(&win, &loadBox, &loadTxt, "Reloading feed...");
                    ytp_load_feed(railIdx >= 0 ? railIdx : 0, railIdx < 0 ? searchBuf : NULL,
                                  cards, &cardCount, heading, sizeof(heading));
                    ytp_hide_loading(&win, &loadBox, &loadTxt);
                    rebuild = true;
                }
            }
            else if (searchBtn.GetState() == STATE_CLICKED) {
                searchBtn.ResetState();
                char tmp[128];
                strncpy(tmp, searchBuf, sizeof(tmp) - 1);
                tmp[sizeof(tmp) - 1] = '\0';
                if (OnScreenKeyboard(tmp, sizeof(tmp), "Search YouTube") && tmp[0]) {
                    strncpy(searchBuf, tmp, sizeof(searchBuf) - 1);
                    searchBuf[sizeof(searchBuf) - 1] = '\0';
                    inChannel = 0;
                    railIdx = -1;
                    page = 0;
                    ytp_show_loading(&win, &loadBox, &loadTxt, "Searching...");
                    ytp_load_feed(-1, searchBuf, cards, &cardCount, heading, sizeof(heading));
                    ytp_hide_loading(&win, &loadBox, &loadTxt);
                    rebuild = true;
                }
            }
            else if (page > 0 && prevBtn.GetState() == STATE_CLICKED) {
                prevBtn.ResetState();
                page--;
                ytp_show_loading(&win, &loadBox, &loadTxt, "Loading page...");
                rebuild = true;
            }
            else if (page + 1 < totalPages && nextBtn.GetState() == STATE_CLICKED) {
                nextBtn.ResetState();
                page++;
                ytp_show_loading(&win, &loadBox, &loadTxt, "Loading page...");
                rebuild = true;
            }

            if (!inChannel) {
                for (int r = 0; r < 6; r++) {
                    if (railBtns[r] && railBtns[r]->GetState() == STATE_CLICKED) {
                        railBtns[r]->ResetState();
                        railIdx = r;
                        page = 0;
                        ytp_show_loading(&win, &loadBox, &loadTxt, r == 5 ? "Loading live streams..." : "Loading feed...");
                        ytp_load_feed(railIdx, NULL, cards, &cardCount, heading, sizeof(heading));
                        ytp_hide_loading(&win, &loadBox, &loadTxt);
                        rebuild = true;
                        break;
                    }
                }
            } else {
                for (int t = 0; t < 4; t++) {
                    if (tabBtns[t] && tabBtns[t]->GetState() == STATE_CLICKED) {
                        tabBtns[t]->ResetState();
                        chTab = t;
                        page = 0;
                        ytp_show_loading(&win, &loadBox, &loadTxt, "Loading tab...");
                        cardCount = WTP_GetChannelTabCards(activeCh.channelId, chTab, cards, YT_MAX_CARDS);
                        if (chTab == 3) {
                            for (int j = 0; j < cardCount; j++) cards[j].isLive = true;
                        }
                        ytp_hide_loading(&win, &loadBox, &loadTxt);
                        rebuild = true;
                        break;
                    }
                }
            }

            for (int i = 0; i < YT_CARDS_PER_PAGE && !rebuild; i++) {
                if (moreBtns[i] && moreBtns[i]->GetState() == STATE_CLICKED) {
                    moreBtns[i]->ResetState();
                    int ci = startIdx + i;
                    if (ci < cardCount && strlen(cards[ci].videoId) == 11) {
                        ytp_show_loading(&win, &loadBox, &loadTxt, "Loading video info...");
                        ytp_hide_loading(&win, &loadBox, &loadTxt);
                        ytp_show_video_info(&cards[ci], &trigB);
                    }
                    continue;
                }
                if (cardBtns[i] && cardBtns[i]->GetState() == STATE_CLICKED) {
                    cardBtns[i]->ResetState();
                    int ci = startIdx + i;
                    if (ci < cardCount) {
                        if (cards[ci].isChannel) {
                            WTP_FetchChannelInfo(cards[ci].videoId, cards[ci].title, &activeCh);
                            snprintf(heading, sizeof(heading), "%s", activeCh.title);
                            inChannel = 1;
                            chTab = 0;
                            page = 0;
                            ytp_show_loading(&win, &loadBox, &loadTxt, "Loading channel...");
                            cardCount = WTP_GetChannelTabCards(activeCh.channelId, 0, cards, YT_MAX_CARDS);
                            ytp_hide_loading(&win, &loadBox, &loadTxt);
                            rebuild = true;
                        } else {
                            ytp_show_loading(&win, &loadBox, &loadTxt,
                                             cards[ci].isLive ? "Connecting live stream..." : "Opening via RiiTube...");
                            bool ok = ytp_play_card(&cards[ci]);
                            ytp_hide_loading(&win, &loadBox, &loadTxt);
                            if (ok) exitLoop = true;
                            rebuild = true;
                        }
                    }
                }
            }
        }

        SuspendGui();
        mainWindow->Remove(&win);
        for (int r = 0; r < 6; r++) {
            delete railBtns[r]; delete railBgs[r]; delete railOvers[r]; delete railLbls[r];
        }
        for (int t = 0; t < 4; t++) {
            delete tabBtns[t]; delete tabBgs[t]; delete tabOvers[t]; delete tabLbls[t];
        }
        for (int i = 0; i < YT_CARDS_PER_PAGE; i++) {
            delete cardBtns[i]; delete cardBgs[i]; delete cardOvers[i];
            delete thumbImgs[i]; delete thumbDatas[i];
            delete cardTitles[i]; delete cardBadges[i]; delete badgeBoxes[i];
            delete moreBtns[i]; delete moreBgs[i]; delete moreOvers[i]; delete moreLbls[i];
        }
        ResumeGui();

        if (needReload) {
            needReload = false;
            ytp_load_feed(railIdx >= 0 ? railIdx : 0, railIdx < 0 ? searchBuf : NULL,
                          cards, &cardCount, heading, sizeof(heading));
        }
    }

    SuspendGui();
    mainWindow->Remove(&backdrop);
    ResumeGui();
    free(cards);
}
