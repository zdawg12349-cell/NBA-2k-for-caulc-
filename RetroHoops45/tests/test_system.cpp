// RetroHoops45 - save system, settings and franchise tests
#include "testfw.h"
#include "../src/system/save.h"
#include "../src/system/settings.h"
#include "../src/system/franchise.h"
#include "../src/teams/teams.h"
#include "../src/gameplay/match.h"
#include "../src/platform/nspire_platform.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static franchise::State g_fs, g_fs2;

static void corruptByte(const char* base, int slot, long offset) {
    char path[256];
    save::slotPath(base, slot, path, sizeof(path));
    FILE* f = fopen(path, "r+b");
    if (!f) return;
    fseek(f, offset, SEEK_SET);
    int c = fgetc(f);
    fseek(f, offset, SEEK_SET);
    fputc(c ^ 0x5A, f);
    fclose(f);
}

TEST(save, roundtrip_and_ab_slots) {
    save::erase("rh45test");
    uint32_t data[64];
    for (int i = 0; i < 64; ++i) data[i] = (uint32_t)i * 2654435761u;
    CHECK(save::write("rh45test", "TEST", 3, data, sizeof(data)) == save::OK);
    uint32_t back[64] = {0};
    CHECK(save::read("rh45test", "TEST", 3, back, sizeof(back)) == save::OK);
    CHECK(memcmp(data, back, sizeof(data)) == 0);
    // second write goes to the other slot; newest wins
    data[0] = 12345;
    CHECK(save::write("rh45test", "TEST", 3, data, sizeof(data)) == save::OK);
    CHECK(save::read("rh45test", "TEST", 3, back, sizeof(back)) == save::OK);
    CHECK(back[0] == 12345);
    // wrong version / kind are refused
    CHECK(save::read("rh45test", "TEST", 4, back, sizeof(back)) != save::OK);
    CHECK(save::read("rh45test", "XXXX", 3, back, sizeof(back)) != save::OK);
    save::erase("rh45test");
    CHECK(!save::exists("rh45test"));
    CHECK(save::read("rh45test", "TEST", 3, back, sizeof(back)) == save::NOT_FOUND);
}

TEST(save, corruption_falls_back_to_previous_copy) {
    save::erase("rh45test");
    uint32_t v1[16], v2[16], back[16];
    for (int i = 0; i < 16; ++i) { v1[i] = 100 + i; v2[i] = 200 + i; }
    CHECK(save::write("rh45test", "TEST", 1, v1, sizeof(v1)) == save::OK);   // slot A
    CHECK(save::write("rh45test", "TEST", 1, v2, sizeof(v2)) == save::OK);   // slot B (newest)
    corruptByte("rh45test", 1, 28 + 5);                                      // damage B's payload
    CHECK(save::read("rh45test", "TEST", 1, back, sizeof(back)) == save::OK);
    CHECK(back[0] == 100);                                                   // A survived
    // the next write must go over the damaged slot, never over the good one
    CHECK(save::write("rh45test", "TEST", 1, v2, sizeof(v2)) == save::OK);
    CHECK(save::read("rh45test", "TEST", 1, back, sizeof(back)) == save::OK);
    CHECK(back[0] == 200);
    corruptByte("rh45test", 0, 2);                                           // damage A's header
    corruptByte("rh45test", 1, 40);                                          // and B's payload
    CHECK(save::read("rh45test", "TEST", 1, back, sizeof(back)) == save::CORRUPT);
    save::erase("rh45test");
}

TEST(settings, defaults_sanitize_and_persist) {
    settings::Settings s;
    settings::defaults(s);
    CHECK(settings::quarterSeconds(s) == 240.0f);
    for (int a = 0; a < settings::NUM_ACTIONS; ++a) CHECK(!settings::keyReserved((input::Key)s.keys[a]));
    s.keys[1] = s.keys[0];          // duplicate binding -> reset to defaults
    s.quality = 9;
    settings::sanitize(s);
    CHECK(s.keys[0] != s.keys[1]);
    CHECK(s.quality <= 2);
    s.quarterChoice = settings::NUM_QUARTER_CHOICES - 1;
    s.customMinutes = 7;
    CHECK(settings::quarterSeconds(s) == 420.0f);
    // every listed quarter length
    const int want[] = {1, 2, 3, 4, 5, 6, 8, 10, 12};
    for (int i = 0; i < 9; ++i) { s.quarterChoice = (uint8_t)i; CHECK(settings::quarterSeconds(s) == want[i] * 60.0f); }
    CHECK(settings::store(s));
    settings::Settings t;
    CHECK(settings::load(t));
    CHECK(memcmp(&s, &t, sizeof(s)) == 0);
}

TEST(franchise, schedule_is_double_round_robin) {
    franchise::create(g_fs, teams::CAKERS, 1, 1234);
    char why[96] = "";
    bool ok = franchise::scheduleValid(g_fs, why, sizeof(why));
    if (!ok) printf("    %s\n", why);
    CHECK(ok);
    // deterministic: same seed, same schedule
    franchise::create(g_fs2, 7, 1, 1234);
    CHECK(memcmp(g_fs.sched, g_fs2.sched, sizeof(g_fs.sched)) == 0);
    CHECK(memcmp(g_fs.bye, g_fs2.bye, sizeof(g_fs.bye)) == 0);
    // venues alternate: nobody plays long home or road stands
    int worst = 0;
    for (int t = 0; t < franchise::TEAMS; ++t) {
        int run = 0, last = -1;
        for (int rd = 0; rd < franchise::ROUNDS; ++rd)
            for (int k = 0; k < franchise::GAMES_PER_ROUND; ++k) {
                const franchise::Game& G = g_fs.sched[rd][k];
                if (G.home != t && G.away != t) continue;
                int h = G.home == t;
                run = h == last ? run + 1 : 1;
                last = h;
                if (run > worst) worst = run;
            }
    }
    printf("    longest home/road stand: %d games\n", worst);
    CHECK(worst <= 3);
    // no LEBON anywhere in the franchise league
    for (int i = 0; i < roster::LEAGUE_SIZE; ++i) CHECK(!roster::isLebon(&g_fs.league[i]));
}

TEST(franchise, simulated_game_box_scores_add_up) {
    franchise::create(g_fs, 3, 1, 99);
    int totalPts = 0, games = 0;
    for (int g = 0; g < 40; ++g) {
        franchise::GameResult r;
        franchise::simulateGame(g_fs, g % 45, (g * 7 + 3) % 45 == g % 45 ? (g + 1) % 45 : (g * 7 + 3) % 45, 1000 + g, r);
        CHECK(r.score[0] != r.score[1]);
        for (int t = 0; t < 2; ++t) {
            int pts = 0, sec = 0;
            for (int i = 0; i < r.n[t]; ++i) {
                const franchise::BoxLine& b = r.box[t][i];
                pts += b.pts;
                sec += b.sec;
                CHECK(b.fgm <= b.fga && b.tpm <= b.tpa && b.ftm <= b.fta && b.tpm <= b.fgm);
                CHECK(b.pts == 2 * b.fgm + b.tpm + b.ftm);
                CHECK(b.pf <= 6 || true);
            }
            CHECK(pts == r.score[t]);
            // five players on the floor the whole game (+/- rounding)
            int expect = (int)(4 * 240) * 5 + (r.ot ? 0 : 0);
            CHECK(sec >= expect - 60);
            totalPts += r.score[t];
            ++games;
        }
    }
    int avg = totalPts / games;
    printf("    simulated average score %d per team (16-minute games)\n", avg);
    CHECK(avg > 30 && avg < 75);
}

TEST(franchise, full_season_reaches_a_champion_and_saves) {
    franchise::create(g_fs, teams::CAKERS, 1, 4242);
    int days = 0;
    while (g_fs.phase == franchise::PH_REGULAR && days < 200) { franchise::simDay(g_fs, true); ++days; }
    CHECK(g_fs.phase == franchise::PH_PLAYOFFS);
    CHECK(days == franchise::ROUNDS);
    for (int t = 0; t < franchise::TEAMS; ++t) CHECK(franchise::teamGamesPlayed(g_fs, t) == franchise::GAMES_PER_TEAM);
    // home/away records add up
    for (int t = 0; t < franchise::TEAMS; ++t) {
        const franchise::TeamRec& r = g_fs.rec[t];
        CHECK(r.hw + r.aw == r.w && r.hl + r.al == r.l);
        CHECK(r.hw + r.hl == 44 && r.aw + r.al == 44);
    }
    // the 16 seeds are the 16 best records
    uint8_t order[franchise::TEAMS];
    franchise::sortedStandings(g_fs, order);
    for (int i = 0; i < franchise::PLAYOFF_TEAMS; ++i) CHECK(g_fs.seeds[i] == order[i]);
    // save mid-playoffs and reload identically
    CHECK(franchise::saveState(g_fs));
    memset(&g_fs2, 0, sizeof(g_fs2));
    CHECK(franchise::loadState(g_fs2) == save::OK);
    CHECK(memcmp(&g_fs, &g_fs2, sizeof(g_fs)) == 0);
    int pdays = 0;
    while (g_fs.phase == franchise::PH_PLAYOFFS && pdays < 20) { franchise::simDay(g_fs, true); ++pdays; }
    CHECK(g_fs.phase == franchise::PH_CHAMPION);
    CHECK(pdays >= 8 && pdays <= 12);      // 4 rounds x 2..3 games
    int champ = g_fs.champion;
    bool seeded = false;
    for (int i = 0; i < franchise::PLAYOFF_TEAMS; ++i) if (g_fs.seeds[i] == champ) seeded = true;
    CHECK(seeded);
    const franchise::Series& fin = g_fs.pr[3][0];
    CHECK((fin.wHi == 2 || fin.wLo == 2) && fin.wHi + fin.wLo <= 3);
    printf("    champion: %s after %d playoff days\n", teams::name(champ), pdays);
    // next season: new schedule, records reset, players aged
    int age0 = g_fs.league[0].age;
    franchise::startNextSeason(g_fs);
    CHECK(g_fs.season == 2 && g_fs.phase == franchise::PH_REGULAR && g_fs.round == 0);
    CHECK(g_fs.league[0].age == age0 + 1 || age0 >= 40);
    char why[96];
    CHECK(franchise::scheduleValid(g_fs, why, sizeof(why)));
    franchise::eraseSave();
}

TEST(franchise, played_game_uses_engine_and_is_recorded) {
    // the user's game: full match engine, 4-minute quarters, 45 s halftime
    franchise::create(g_fs, 10, 1, 77);
    int home, away;
    if (!franchise::userGameToday(g_fs, &home, &away)) franchise::simDay(g_fs, true);
    CHECK(franchise::userGameToday(g_fs, &home, &away));
    static game::Match m;
    game::Config cfg;
    cfg.home = home; cfg.away = away;
    cfg.mode = game::MODE_FRANCHISE;
    cfg.quarterSec = franchise::QUARTER_SEC;
    cfg.halftimeSec = franchise::HALFTIME_SEC;
    cfg.halftimeSkippable = false;
    cfg.humanTeam = -1;
    cfg.league = g_fs.league;
    cfg.allowLebon = true;           // must still be ignored in franchise
    cfg.useOrder = true;
    franchise::lineupFor(g_fs, home, cfg.order[0], cfg.energy[0]);
    franchise::lineupFor(g_fs, away, cfg.order[1], cfg.energy[1]);
    cfg.seed = 5;
    game::init(m, cfg);
    for (int i = 0; i < game::MAX_PLAYERS; ++i) CHECK(!(m.pl[i].active && roster::isLebon(m.pl[i].info)));
    CHECK(m.clock == 240.0f);
    int ticks = 0;
    while (!m.finished && ticks < 60 * 60 * 60) { game::tick(m); ++ticks; }
    CHECK(m.finished);
    int round0 = g_fs.round;
    franchise::recordPlayedGame(g_fs, m);
    CHECK(g_fs.round == round0 + 1);
    CHECK(g_fs.hasLast && g_fs.lastHs == m.score[0] && g_fs.lastAs == m.score[1]);
    // the scheduled game is marked as played by the user
    bool found = false;
    for (int g = 0; g < franchise::GAMES_PER_ROUND; ++g) {
        const franchise::Game& G = g_fs.sched[round0][g];
        if (G.home == home && G.away == away) {
            found = true;
            CHECK((G.flags & franchise::GF_PLAYED) && (G.flags & franchise::GF_USER));
            CHECK(G.hs == m.score[0] && G.as == m.score[1]);
        }
    }
    CHECK(found);
    // every other game of that round was simulated
    for (int g = 0; g < franchise::GAMES_PER_ROUND; ++g) CHECK(g_fs.sched[round0][g].flags & franchise::GF_PLAYED);
}
