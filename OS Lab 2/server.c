#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t received_hup;
static volatile sig_atomic_t stopping;

static void handle_signal(int signal_number)
{
    if (signal_number == SIGHUP)
        received_hup = 1;
    else
        stopping = 1;
}

static int prepare_signals(sigset_t *wait_mask)
{
    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGHUP);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &blocked, wait_mask) == -1) {
        perror("sigprocmask");
        return -1;
    }

    struct sigaction action = {0};
    action.sa_handler = handle_signal;
    action.sa_mask = blocked;
    if (sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return -1;
    }

    /* pselect temporarily unblocks these signals, even if inherited blocked. */
    sigdelset(wait_mask, SIGHUP);
    sigdelset(wait_mask, SIGINT);
    sigdelset(wait_mask, SIGTERM);
    return 0;
}

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl");
        return -1;
    }
    return 0;
}

static int open_listener(unsigned short port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return -1;
    }

    int reuse = 1;
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (fd >= FD_SETSIZE)
        fputs("Listener descriptor exceeds FD_SETSIZE\n", stderr);
    else if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1)
        perror("setsockopt");
    else if (bind(fd, (struct sockaddr *)&address, sizeof(address)) == -1)
        perror("bind");
    else if (listen(fd, 16) == -1)
        perror("listen");
    else if (set_nonblocking(fd) == 0)
        return fd;

    close(fd);
    return -1;
}

static int would_retry(int error)
{
    return error == EINTR || error == EAGAIN || error == EWOULDBLOCK;
}

static int accept_client(int listener, int *client)
{
    int incoming = accept(listener, NULL, NULL);
    if (incoming == -1) {
        if (would_retry(errno) || errno == ECONNABORTED)
            return 0;
        perror("accept");
        return -1;
    }

    puts("New TCP connection");
    if (*client != -1) {
        puts("Extra client closed");
    } else if (incoming >= FD_SETSIZE) {
        fputs("Client descriptor exceeds FD_SETSIZE\n", stderr);
    } else if (set_nonblocking(incoming) == 0) {
        *client = incoming;
        return 0;
    }

    close(incoming);
    return 0;
}

static void read_client(int *client)
{
    char buffer[4096];
    ssize_t received = recv(*client, buffer, sizeof(buffer), 0);
    if (received > 0) {
        printf("Received %zd bytes\n", received);
        return;
    }
    if (received == -1) {
        if (would_retry(errno))
            return;
        perror("recv");
    }

    close(*client);
    *client = -1;
    puts("Client disconnected");
}

static int serve(int listener, const sigset_t *wait_mask)
{
    int client = -1;
    int status = EXIT_SUCCESS;
    while (!stopping) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener, &readable);
        if (client != -1)
            FD_SET(client, &readable);
        int max_fd = client > listener ? client : listener;

        int ready = pselect(max_fd + 1, &readable, NULL, NULL, NULL, wait_mask);
        int wait_error = errno;
        if (received_hup) {
            received_hup = 0;
            puts("Received SIGHUP");
        }
        if (stopping)
            break;
        if (ready == -1) {
            if (wait_error == EINTR)
                continue;
            errno = wait_error;
            perror("pselect");
            status = EXIT_FAILURE;
            break;
        }

        /* Read only a client that was already in this iteration's fd_set. */
        if (client != -1 && FD_ISSET(client, &readable))
            read_client(&client);
        if (FD_ISSET(listener, &readable) && accept_client(listener, &client) == -1) {
            status = EXIT_FAILURE;
            break;
        }
    }

    if (client != -1)
        close(client);
    return status;
}

int main(int argc, char **argv)
{
    long port = 5555;
    if (argc == 2) {
        char *end;
        errno = 0;
        port = strtol(argv[1], &end, 10);
        if (errno == ERANGE || end == argv[1] || *end != '\0')
            port = 0;
    }
    if (argc > 2 || port < 1 || port > 65535) {
        fprintf(stderr, "Usage: %s [PORT (1-65535)]\n", argv[0]);
        return EXIT_FAILURE;
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    sigset_t wait_mask;
    if (prepare_signals(&wait_mask) == -1)
        return EXIT_FAILURE;

    int listener = open_listener((unsigned short)port);
    if (listener == -1)
        return EXIT_FAILURE;

    printf("Listening on 0.0.0.0:%ld (PID %ld)\n", port, (long)getpid());
    int status = serve(listener, &wait_mask);
    close(listener);
    return status;
}
