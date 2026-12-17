#include "console_client.h"
#include "writeros/projects.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/socket.h>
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

char writeros_console_switch(int fd)
{
    if(send(fd, "S", 1U, MSG_NOSIGNAL) != 1) return 'F';
    char response;
    ssize_t result;
    do result = read(fd, &response, 1U);
    while(result < 0 && errno == EINTR);
    return result == 1 ? response : 'F';
}

writeros_book_watch writeros_console_watch(const char *book_path)
{
    writeros_book_watch watch = {.fd = -1};
    if(book_path == NULL) return watch;
    char folder[WRITEROS_PROJECT_PATH], pages[WRITEROS_PROJECT_PATH + 8U];
    int length = snprintf(folder, sizeof(folder), "%s", book_path);
    if(length < 0 || (size_t)length >= sizeof(folder)) return watch;
    char *slash = strrchr(folder, '/');
    (void)snprintf(watch.manifest, sizeof(watch.manifest), "%s", slash == NULL ? folder : slash + 1);
    if(slash == NULL) (void)snprintf(folder, sizeof(folder), ".");
    else if(slash == folder) folder[1] = '\0';
    else *slash = '\0';
    (void)snprintf(pages, sizeof(pages), "%s/pages", folder);
    watch.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if(watch.fd < 0) return watch;
    uint32_t mask = IN_ONLYDIR | IN_DONT_FOLLOW | IN_CLOSE_WRITE | IN_MODIFY | IN_MOVED_TO | IN_MOVED_FROM |
                    IN_ATTRIB | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_UNMOUNT;
    watch.book = inotify_add_watch(watch.fd, folder, mask);
    if(watch.book < 0 || (inotify_add_watch(watch.fd, pages, mask) < 0 && errno != ENOENT)) {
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
               strcmp(event->name, "pages") == 0 || strcmp(event->name, ".book.json.bak") == 0) {
                changed = true;
                break;
            }
            offset += sizeof(*event) + event->len;
        }
    } while(!changed);
    (void)close(watch->fd);
    return changed;
}
