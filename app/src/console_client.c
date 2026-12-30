#include "console_client.h"
#include "core_internal.h"
#include "writeros/projects.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

int writeros_console_descriptor(void)
{
    const char *value = getenv("WRITEROS_VT_FD");
    if(value == NULL) return -1;
    char *end;
    long number = strtol(value, &end, 10);
    bool valid = *value != '\0' && *end == '\0' && number >= 3L && number <= INT_MAX;
    (void)unsetenv("WRITEROS_VT_FD");
    if(!valid) return -1;
    int fd = (int)number;
    int type;
    socklen_t size = sizeof(type);
    if(getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) != 0 || type != SOCK_STREAM ||
       fcntl(fd, F_SETFD, FD_CLOEXEC) != 0) return -1;
    return fd;
}

static char broker_request(int fd, char request)
{
    if(send(fd, &request, 1U, MSG_NOSIGNAL) != 1) return 'F';
    char response;
    ssize_t result;
    do result = read(fd, &response, 1U);
    while(result < 0 && errno == EINTR);
    return result == 1 ? response : 'F';
}

char writeros_console_switch(int fd)
{
    return broker_request(fd, 'S');
}

bool writeros_network_request(char action, const char *ssid, const char *password)
{
    unsigned char request[97] = {(unsigned char)action};
    size_t size = 1U;
    if(action == 'C') {
        if(ssid == NULL || password == NULL) return false;
        size_t name = strlen(ssid), key = strlen(password);
        if(name == 0U || name > 32U || key < 8U || key > 63U) return false;
        request[1] = (unsigned char)name;
        memcpy(request + 2U, ssid, name);
        memcpy(request + 2U + name, password, key);
        size = 2U + name + key;
    }
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if(fd < 0) return false;
    const struct sockaddr_un control = {.sun_family = AF_UNIX, .sun_path = "/run/writeros-network/control"};
    const struct timeval limit = {.tv_sec = 2};
    char response;
    bool ok = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)) == 0 &&
              connect(fd, (const struct sockaddr *)&control, sizeof(control)) == 0 &&
              send(fd, request, size, MSG_NOSIGNAL) == (ssize_t)size &&
              recv(fd, &response, 1U, 0) == 1 && response == 'K';
    (void)close(fd);
    return ok;
}

writeros_book_watch writeros_console_watch(const char *book_path)
{
    writeros_book_watch watch = {.fd = -1};
    if(book_path == NULL) return watch;
    char folder[WRITEROS_PROJECT_PATH];
    int length = snprintf(folder, sizeof(folder), "%s", book_path);
    if(length < 0 || (size_t)length >= sizeof(folder)) return watch;
    char *slash = strrchr(folder, '/');
    (void)snprintf(watch.manifest, sizeof(watch.manifest), "%s", slash == NULL ? folder : slash + 1);
    if(slash == NULL) (void)snprintf(folder, sizeof(folder), ".");
    else if(slash == folder) folder[1] = '\0';
    else *slash = '\0';
    watch.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if(watch.fd < 0) return watch;
    uint32_t mask = IN_ONLYDIR | IN_DONT_FOLLOW | IN_CLOSE_WRITE | IN_MODIFY | IN_MOVED_TO | IN_MOVED_FROM |
                    IN_ATTRIB | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_UNMOUNT;
    watch.book = inotify_add_watch(watch.fd, folder, mask);
    if(watch.book < 0) {
        (void)close(watch.fd);
        watch.fd = -1;
    }
    return watch;
}

bool writeros_console_changed(writeros_book_watch *watch)
{
    if(watch->fd < 0) return true;
    _Alignas(struct inotify_event) char bytes[4096];
    bool changed = false;
    ssize_t result;
    do {
        result = read(watch->fd, bytes, sizeof(bytes));
        if(result < 0 && errno == EINTR) continue;
        if(result <= 0) {
            changed = result == 0 || errno != EAGAIN;
            break;
        }
        for(size_t offset = 0; offset < (size_t)result;) {
            const struct inotify_event *event = (const struct inotify_event *)(bytes + offset);
            if(event->wd != watch->book || event->len == 0U || strcmp(event->name, watch->manifest) == 0 ||
               strcmp(event->name, ".book.json.bak") == 0) {
                changed = true;
                break;
            }
            offset += sizeof(*event) + event->len;
        }
    } while(!changed);
    (void)close(watch->fd);
    return changed;
}
