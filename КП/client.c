#include "common.h"
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>
static void send_req(int fd, int cmd, const char *login, const char *arg) {
    Req r = {0};
    r.cmd = cmd;
    r.pid = getpid();
    snprintf(r.login, sizeof(r.login), "%s", login);
    if (arg) snprintf(r.arg, sizeof(r.arg), "%s", arg);
    (void)write(fd, &r, sizeof(r));
}
int main(void) {
    signal(SIGPIPE, SIG_IGN);
char login[32];
printf("Логин: ");
if (scanf("%31s", login) != 1) return 1;
int ch;
while ((ch = getchar()) != '\n' && ch != EOF);

char cli_fifo[64];
snprintf(cli_fifo, sizeof(cli_fifo), "/tmp/bs_cli_%d", (int)getpid());
unlink(cli_fifo);
if (mkfifo(cli_fifo, 0666) == -1) { perror("mkfifo"); return 1; }

int cli_fd = open(cli_fifo, O_RDWR);
int srv_fd = open(SRV_FIFO, O_WRONLY);
if (cli_fd == -1 || srv_fd == -1) {
    fprintf(stderr, "Не удалось подключиться к серверу.\n");
    unlink(cli_fifo);
    return 1;
}

send_req(srv_fd, CMD_LOGIN, login, "");
Resp resp;
if (read(cli_fd, &resp, sizeof(resp)) != (ssize_t)sizeof(resp) || !resp.ok) {
    printf("%s\n", resp.text);
    close(cli_fd); close(srv_fd); unlink(cli_fifo);
    return 1;
}
printf("%s\n> ", resp.text);
fflush(stdout);

char line[128];
while (1) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    FD_SET(cli_fd, &fds);
    int maxfd = (cli_fd > STDIN_FILENO ? cli_fd : STDIN_FILENO) + 1;

    if (select(maxfd, &fds, NULL, NULL, NULL) <= 0) break;

    if (FD_ISSET(cli_fd, &fds)) {
        if (read(cli_fd, &resp, sizeof(resp)) != (ssize_t)sizeof(resp)) break;
        printf("\n%s\n> ", resp.text);
        fflush(stdout);
    }

    if (FD_ISSET(STDIN_FILENO, &fds)) {
        if (!fgets(line, sizeof(line), stdin)) break;
        char cmd[16] = "", arg[32] = "";
        sscanf(line, "%15s %31s", cmd, arg);

        if (strcmp(cmd, "create") == 0)      send_req(srv_fd, CMD_CREATE, login, arg);
        else if (strcmp(cmd, "join") == 0)   send_req(srv_fd, CMD_JOIN, login, arg);
        else if (strcmp(cmd, "invite") == 0) send_req(srv_fd, CMD_INVITE, login, arg);
        else if (strcmp(cmd, "accept") == 0) send_req(srv_fd, CMD_ACCEPT, login, arg);
        else if (strcmp(cmd, "shoot") == 0)  send_req(srv_fd, CMD_SHOOT, login, arg);
        else if (strcmp(cmd, "list") == 0)   send_req(srv_fd, CMD_LIST, login, "");
        else if (strcmp(cmd, "quit") == 0) {
            send_req(srv_fd, CMD_QUIT, login, "");
            break;
        } else if (cmd[0]) {
            printf("Неизвестная команда.\n> ");
            fflush(stdout);
        }
    }
}

send_req(srv_fd, CMD_QUIT, login, "");
close(cli_fd);
close(srv_fd);
unlink(cli_fifo);
return 0;
}
