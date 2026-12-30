#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

enum { WRITER_VT = 1, SHELL_VT = 2 };

static bool drop_privileges(const struct passwd *user, bool app)
{
    int groups = app ? initgroups(user->pw_name, user->pw_gid) : setgroups(0, NULL);
    return groups == 0 && setgid(user->pw_gid) == 0 && setuid(user->pw_uid) == 0 &&
           prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) == 0;
}

static unsigned active_vt(int terminal)
{
    struct vt_stat state;
    return ioctl(terminal, VT_GETSTATE, &state) == 0 ? state.v_active : 0U;
}

static bool activate(int terminal, unsigned number)
{
    if(ioctl(terminal, VT_ACTIVATE, number) != 0) return false;
    for(unsigned attempt = 0; attempt < 100U; ++attempt) {
        if(active_vt(terminal) == number) return true;
        (void)poll(NULL, 0, 20);
    }
    return false;
}

static bool writer_mode(int writer)
{
    return activate(writer, WRITER_VT) && ioctl(writer, KDSKBMODE, K_OFF) == 0 &&
           ioctl(writer, KDSETMODE, KD_GRAPHICS) == 0;
}

static void start_shell(int terminal, const struct passwd *user)
{
    if(setsid() < 0 || ioctl(terminal, TIOCSCTTY, 1) != 0 || tcsetpgrp(terminal, getpgrp()) != 0 ||
       dup2(terminal, STDIN_FILENO) < 0 || dup2(terminal, STDOUT_FILENO) < 0 || dup2(terminal, STDERR_FILENO) < 0 ||
       !drop_privileges(user, false)) _exit(126);
    if(chdir("/data") != 0 && chdir("/") != 0) _exit(126);
    if(write(STDOUT_FILENO, "\033c", 2U) != 2) _exit(126);
    char *const arguments[] = {"bash", "--noprofile", "--rcfile", "/etc/writeros-shell.bashrc", "-i", NULL};
    char *const environment[] = {"HOME=/data", "USER=writeros", "LOGNAME=writeros", "SHELL=/bin/bash",
                                  "TERM=linux", "PATH=/usr/bin:/bin", "PYTHONNOUSERSITE=1", NULL};
    execve("/bin/bash", arguments, environment);
    _exit(127);
}

static bool keyboard_return(int writer, int socket, pid_t shell)
{
    while(true) {
        int status;
        pid_t completed = waitpid(shell, &status, WNOHANG);
        if(completed == shell || (completed < 0 && errno != EINTR)) return false;
        if(active_vt(writer) != SHELL_VT) return true;
        struct pollfd client = { .fd = socket, .events = POLLIN };
        if(poll(&client, 1, 60) > 0) return true;
    }
}

static void terminate_shell_children(pid_t app, pid_t sharing)
{
    /* Kill only children reparented to this broker when the shell exits. */
    while(true) {
        FILE *children = fopen("/proc/thread-self/children", "r");
        if(children == NULL) return;
        int child;
        bool found = false;
        while(fscanf(children, "%d", &child) == 1) {
            if(child <= 1 || child == app || child == sharing) continue;
            found = true;
            (void)kill(child, SIGKILL);
            while(waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
            break;
        }
        (void)fclose(children);
        if(!found) return;
    }
}

static char run_shell(int writer, int socket, pid_t app, pid_t sharing, const struct passwd *user)
{
    int terminal = open("/dev/tty2", O_RDWR | O_NOCTTY | O_CLOEXEC);
    if(terminal < 0 || ioctl(writer, KDSETMODE, KD_TEXT) != 0 || ioctl(terminal, KDSETMODE, KD_TEXT) != 0 ||
       ioctl(terminal, KDSKBMODE, K_UNICODE) != 0 || !activate(terminal, SHELL_VT)) {
        (void)fprintf(stderr, "writeros-console: unable to activate VT2: %s\n", strerror(errno));
        if(terminal >= 0) close(terminal);
        return writer_mode(writer) ? 'E' : 'F';
    }
    pid_t shell = fork();
    if(shell == 0) start_shell(terminal, user);
    if(shell > 0 && keyboard_return(writer, socket, shell)) {
        (void)ioctl(terminal, TIOCVHANGUP);
        (void)kill(-shell, SIGKILL);
        (void)kill(shell, SIGKILL);
        while(waitpid(shell, NULL, 0) < 0 && errno == EINTR) {}
    }
    if(shell > 0) terminate_shell_children(app, sharing);
    close(terminal);
    if(!writer_mode(writer)) return 'F';
    return shell > 0 ? 'R' : 'E';
}

/* The network daemon starts after local sign-in and serves a private Unix socket. */
static pid_t start_network(void)
{
    if(getenv("WRITEROS_NETWORK") == NULL) return 0;
    pid_t network = fork();
    if(network == 0) {
        char *const command[] = {"python3", "-I", "/usr/libexec/writeros-network", NULL};
        char *const environment[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL=C", NULL};
        execve("/usr/bin/python3", command, environment);
        _exit(127);
    }
    return network;
}

int main(void)
{
    struct passwd *user = getpwnam("writeros");
    if(geteuid() != 0U || user == NULL || user->pw_uid == 0U) return 1;
    int writer = open("/dev/tty1", O_RDWR | O_NOCTTY | O_CLOEXEC);
    int pair[2];
    if(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) return 1;
    int old_keyboard = K_UNICODE;
    if(writer >= 0) (void)ioctl(writer, KDGKBMODE, &old_keyboard);
    bool available = writer >= 0 && access("/dev/tty2", R_OK | W_OK) == 0 &&
                     prctl(PR_SET_CHILD_SUBREAPER, 1L, 0L, 0L, 0L) == 0 && writer_mode(writer);
    pid_t sharing = start_network();
    pid_t app = fork();
    if(app == 0) {
        close(pair[0]);
        char descriptor[24];
        (void)snprintf(descriptor, sizeof(descriptor), "%d", pair[1]);
        if(available && (fcntl(pair[1], F_SETFD, 0) != 0 || setenv("WRITEROS_VT_FD", descriptor, 1) != 0)) _exit(126);
        if(!drop_privileges(user, true)) _exit(126);
        execl("/usr/bin/writeros", "writeros", (char *)NULL);
        _exit(127);
    }
    close(pair[1]);
    if(app > 0 && available) {
        char request;
        ssize_t result;
        while((result = read(pair[0], &request, 1U)) != 0) {
            if(result < 0 && errno == EINTR) continue;
            if(result < 0) break;
            char response = 'E';
            if(request == 'S') response = run_shell(writer, pair[0], app, sharing, user);
            else break;
            if(send(pair[0], &response, 1U, MSG_NOSIGNAL) != 1 || response == 'F') break;
        }
    }
    close(pair[0]);
    if(sharing > 0) {
        (void)kill(sharing, SIGTERM);
        while(waitpid(sharing, NULL, 0) < 0 && errno == EINTR) {}
    }
    if(writer >= 0) {
        (void)ioctl(writer, KDSETMODE, KD_TEXT);
        (void)ioctl(writer, KDSKBMODE, old_keyboard);
    }
    if(app < 0) return 1;
    int status;
    pid_t completed;
    do completed = waitpid(app, &status, 0);
    while(completed < 0 && errno == EINTR);
    return completed == app && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
