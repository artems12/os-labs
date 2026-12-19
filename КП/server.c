#include "common.h"

#include <ctype.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_PLAYERS 32
#define MAX_GAMES   16

typedef struct {
    char cell[N][N];
    int alive;
} Board;

typedef struct {
    int active;
    char login[32];
    int fd;
    int game;
} Player;

typedef struct {
    int active;
    int started;
    char name[32];
    int p[2];
    int invited;
    int turn;
    Board b[2];
} Game;

static Player players[MAX_PLAYERS];
static Game games[MAX_GAMES];
static volatile sig_atomic_t running = 1;
static int srv_fd = -1;

static void on_sig(int sig) {
    (void)sig;
    running = 0;
    if (srv_fd != -1) close(srv_fd);
}

static void send_resp(int fd, int ok, const char *text) {
    Resp r;
    r.ok = ok;
    snprintf(r.text, sizeof(r.text), "%s", text);
    (void)write(fd, &r, sizeof(r));
}

static int find_player(const char *login) {
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (players[i].active && strcmp(players[i].login, login) == 0)
            return i;
    return -1;
}

static int find_game(const char *name) {
    for (int i = 0; i < MAX_GAMES; i++)
        if (games[i].active && strcmp(games[i].name, name) == 0)
            return i;
    return -1;
}

static int can_place(const Board *b, int r, int c, int len, int horiz) {
    for (int i = 0; i < len; i++) {
        int nr = r + (horiz ? 0 : i), nc = c + (horiz ? i : 0);
        if (nr < 0 || nr >= N || nc < 0 || nc >= N) return 0;
        for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++) {
                int tr = nr + dr, tc = nc + dc;
                if (tr >= 0 && tr < N && tc >= 0 && tc < N && b->cell[tr][tc] != '.')
                    return 0;
            }
    }
    return 1;
}

static void place_ships(Board *b) {
    const int ships[] = {4, 3, 3, 2, 2, 2, 1, 1, 1, 1};
    while (1) {
        memset(b->cell, '.', sizeof(b->cell));
        b->alive = 0;
        int ok = 1;
        for (int s = 0; s < 10; s++) {
            int placed = 0;
            for (int tries = 0; tries < 200; tries++) {
                int r = rand() % N, c = rand() % N, h = rand() % 2;
                if (can_place(b, r, c, ships[s], h)) {
                    for (int i = 0; i < ships[s]; i++)
                        b->cell[r + (h ? 0 : i)][c + (h ? i : 0)] = 'S';
                    b->alive += ships[s];
                    placed = 1;
                    break;
                }
            }
            if (!placed) { ok = 0; break; }
        }
        if (ok) return;
    }
}

static int is_sunk(const Board *b, int r, int c) {
    const int dr[4] = {-1, 1, 0, 0}, dc[4] = {0, 0, -1, 1};
    for (int d = 0; d < 4; d++) {
        int nr = r + dr[d], nc = c + dc[d];
        while (nr >= 0 && nr < N && nc >= 0 && nc < N) {
            if (b->cell[nr][nc] == 'S') return 0;
            if (b->cell[nr][nc] != 'X') break;
            nr += dr[d];
            nc += dc[d];
        }
    }
    return 1;
}

static void format_boards(char *buf, size_t sz, const char *hdr, const Board *own, const Board *enemy) {
    int n = snprintf(buf, sz, "%s\n"
                              "     Ваше поле                 Поле соперника\n"
                              "   A B C D E F G H I J       A B C D E F G H I J\n", hdr);
    for (int r = 0; r < N; r++) {
        n += snprintf(buf + n, sz - n, "%2d ", r + 1);
        for (int c = 0; c < N; c++)
            n += snprintf(buf + n, sz - n, "%c ", own->cell[r][c]);
        n += snprintf(buf + n, sz - n, "   %2d ", r + 1);
        for (int c = 0; c < N; c++) {
            char ch = enemy->cell[r][c];
            n += snprintf(buf + n, sz - n, "%c ", ch == 'S' ? '.' : ch);
        }
        n += snprintf(buf + n, sz - n, "\n");
    }
}

static void start_game(int gi) {
    Game *g = &games[gi];
    g->started = 1;
    g->turn = 0;
    place_ships(&g->b[0]);
    place_ships(&g->b[1]);

    char msg[1024], hdr[128];
    snprintf(hdr, sizeof(hdr), "Игра '%s' началась! Ваш ход (shoot A1..J10).", g->name);
    format_boards(msg, sizeof(msg), hdr, &g->b[0], &g->b[1]);
    send_resp(players[g->p[0]].fd, 1, msg);

    snprintf(hdr, sizeof(hdr), "Игра '%s' началась! Ход игрока %s.", g->name, players[g->p[0]].login);
    format_boards(msg, sizeof(msg), hdr, &g->b[1], &g->b[0]);
    send_resp(players[g->p[1]].fd, 1, msg);
}

static void handle_req(const Req *req) {
    if (req->cmd == CMD_LOGIN) {
        char path[64];
        snprintf(path, sizeof(path), "/tmp/bs_cli_%d", (int)req->pid);
        int fd = open(path, O_WRONLY);
        if (fd == -1) return;

        if (!req->login[0] || find_player(req->login) != -1) {
            send_resp(fd, 0, "Логин пуст или уже занят.");
            close(fd);
            return;
        }
        int pi = -1;
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (!players[i].active) { pi = i; break; }
        if (pi == -1) {
            send_resp(fd, 0, "Сервер переполнен.");
            close(fd);
            return;
        }
        players[pi].active = 1;
        snprintf(players[pi].login, sizeof(players[pi].login), "%s", req->login);
        players[pi].fd = fd;
        players[pi].game = -1;
        printf("[+] %s\n", req->login);
        send_resp(fd, 1, "Вы вошли. Команды: create <имя>, join <имя>, invite <логин>, accept <имя>, list, shoot <A5>, quit");
        return;
    }

    int pi = find_player(req->login);
    if (pi == -1) return;
    Player *p = &players[pi];

    if (req->cmd == CMD_QUIT) {
        if (p->game != -1) {
            Game *g = &games[p->game];
            int other = (g->p[0] == pi) ? g->p[1] : g->p[0];
            if (other != -1 && players[other].active) {
                players[other].game = -1;
                send_resp(players[other].fd, 1, "Соперник вышел. Игра завершена.");
            }
            g->active = 0;
        }
        printf("[-] %s\n", p->login);
        close(p->fd);
        p->active = 0;
        return;
    }

    if (req->cmd == CMD_LIST) {
        char buf[1024];
        int n = snprintf(buf, sizeof(buf), "Игроки:\n");
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (players[i].active)
                n += snprintf(buf + n, sizeof(buf) - n, " - %s%s\n",
                              players[i].login, players[i].game == -1 ? "" : " (в игре)");
        n += snprintf(buf + n, sizeof(buf) - n, "Свободные игры:\n");
        for (int i = 0; i < MAX_GAMES; i++)
            if (games[i].active && !games[i].started)
                n += snprintf(buf + n, sizeof(buf) - n, " - %s (создатель: %s)\n",
                              games[i].name, players[games[i].p[0]].login);
        send_resp(p->fd, 1, buf);
        return;
    }

    if (req->cmd == CMD_CREATE) {
        if (p->game != -1 || !req->arg[0] || find_game(req->arg) != -1) {
            send_resp(p->fd, 0, "Нельзя создать игру (вы уже в игре или имя занято).");
            return;
        }
        int gi = -1;
        for (int i = 0; i < MAX_GAMES; i++)
            if (!games[i].active) { gi = i; break; }
        if (gi == -1) {
            send_resp(p->fd, 0, "Слишком много игр.");
            return;
        }
        games[gi] = (Game){ .active = 1, .started = 0, .p = {pi, -1}, .invited = -1 };
        snprintf(games[gi].name, sizeof(games[gi].name), "%s", req->arg);
        p->game = gi;
        send_resp(p->fd, 1, "Игра создана. Ожидание второго игрока...");
        return;
    }

    if (req->cmd == CMD_JOIN) {
        int gi = find_game(req->arg);
        if (p->game != -1 || gi == -1 || games[gi].started) {
            send_resp(p->fd, 0, "Не удалось присоединиться к игре.");
            return;
        }
        games[gi].p[1] = pi;
        p->game = gi;
        start_game(gi);
        return;
    }

    if (req->cmd == CMD_INVITE) {
        int ti = find_player(req->arg);
        if (ti == -1 || ti == pi || players[ti].game != -1) {
            send_resp(p->fd, 0, "Игрок не найден или уже в игре.");
            return;
        }
        int gi = p->game;
        if (gi == -1) {
            for (int i = 0; i < MAX_GAMES; i++)
                if (!games[i].active) { gi = i; break; }
            if (gi == -1) { send_resp(p->fd, 0, "Нет слотов для игр."); return; }
            games[gi] = (Game){ .active = 1, .started = 0, .p = {pi, -1}, .invited = ti };
            snprintf(games[gi].name, sizeof(games[gi].name), "inv_%.12s_%.12s", p->login, players[ti].login);
            p->game = gi;
        } else if (games[gi].started) {
            send_resp(p->fd, 0, "Ваша игра уже началась.");
            return;
        } else {
            games[gi].invited = ti;
        }

        char msg[256];
        snprintf(msg, sizeof(msg), "Игрок %s приглашает вас в игру '%s'. Введите: accept %s",
                 p->login, games[gi].name, games[gi].name);
        send_resp(players[ti].fd, 1, msg);
        send_resp(p->fd, 1, "Приглашение отправлено.");
        return;
    }

    if (req->cmd == CMD_ACCEPT) {
        int gi = find_game(req->arg);
        if (p->game != -1 || gi == -1 || games[gi].started || games[gi].invited != pi) {
            send_resp(p->fd, 0, "Нет такого приглашения.");
            return;
        }
        games[gi].p[1] = pi;
        p->game = gi;
        start_game(gi);
        return;
    }

    if (req->cmd == CMD_SHOOT) {
        if (p->game == -1 || !games[p->game].started) {
            send_resp(p->fd, 0, "Вы не в активной игре.");
            return;
        }
        Game *g = &games[p->game];
        int me = (g->p[0] == pi) ? 0 : 1, en = 1 - me;
        if (g->turn != me) {
            send_resp(p->fd, 0, "Сейчас ход соперника.");
            return;
        }

        int c = toupper((unsigned char)req->arg[0]) - 'A';
        int r = atoi(req->arg + 1) - 1;
        if (c < 0 || c >= N || r < 0 || r >= N) {
            send_resp(p->fd, 0, "Неверная координата (нужно A1..J10).");
            return;
        }
        Board *tb = &g->b[en];
        if (tb->cell[r][c] == 'X' || tb->cell[r][c] == '*') {
            send_resp(p->fd, 0, "Сюда уже стреляли.");
            return;
        }

        char m1[1024], m2[1024], h1[128], h2[128];
        if (tb->cell[r][c] == 'S') {
            tb->cell[r][c] = 'X';
            tb->alive--;
            if (tb->alive == 0) {
                format_boards(m1, sizeof(m1), "ПОБЕДА! Все корабли соперника потоплены.", &g->b[me], &g->b[en]);
                format_boards(m2, sizeof(m2), "ПОРАЖЕНИЕ! Все ваши корабли потоплены.", &g->b[en], &g->b[me]);
                send_resp(players[g->p[me]].fd, 1, m1);
                send_resp(players[g->p[en]].fd, 1, m2);
                players[g->p[0]].game = -1;
                players[g->p[1]].game = -1;
                g->active = 0;
                return;
            }
            const char *st = is_sunk(tb, r, c) ? "УБИЛ!" : "РАНИЛ!";
            snprintf(h1, sizeof(h1), "Выстрел %s: %s Ваш ход.", req->arg, st);
            snprintf(h2, sizeof(h2), "Соперник (%s): %s Ход соперника.", req->arg, st);
        } else {
            tb->cell[r][c] = '*';
            g->turn = en;
            snprintf(h1, sizeof(h1), "Выстрел %s: МИМО. Ход соперника.", req->arg);
            snprintf(h2, sizeof(h2), "Соперник (%s): МИМО. Ваш ход!", req->arg);
        }
        format_boards(m1, sizeof(m1), h1, &g->b[me], &g->b[en]);
        format_boards(m2, sizeof(m2), h2, &g->b[en], &g->b[me]);
        send_resp(players[g->p[me]].fd, 1, m1);
        send_resp(players[g->p[en]].fd, 1, m2);
    }
}

int main(void) {
    srand((unsigned)time(NULL));
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    unlink(SRV_FIFO);
    if (mkfifo(SRV_FIFO, 0666) == -1) { perror("mkfifo"); return 1; }

    srv_fd = open(SRV_FIFO, O_RDWR);
    if (srv_fd == -1) { perror("open"); unlink(SRV_FIFO); return 1; }

    printf("Сервер запущен.\n");
    Req req;
    while (running && read(srv_fd, &req, sizeof(req)) == (ssize_t)sizeof(req))
        handle_req(&req);

    unlink(SRV_FIFO);
    return 0;
}
