#ifndef COMMON_H
#define COMMON_H
#include <sys/types.h>
#define SRV_FIFO "/tmp/bs_srv_fifo"
#define N 10
enum {
    CMD_LOGIN = 1,
    CMD_CREATE,
    CMD_JOIN,
    CMD_INVITE,
    CMD_ACCEPT,
    CMD_SHOOT,
    CMD_LIST,
    CMD_QUIT
};
typedef struct {
    int cmd;
    pid_t pid;
    char login[32];
    char arg[32];
} Req;
typedef struct {
    int ok;
    char text[1024];
} Resp;
#endif
