#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <syslog.h>
#include <getopt.h>
#include <errno.h>
#include <stdbool.h>

enum mode_t
{
    foreground,
    background,
};

enum mode_t mode = foreground; // run in foreground by default


#define DEFAULT_LOG_FILE "/var/tmp/log_server_log.txt"
static char *log_file = DEFAULT_LOG_FILE;

#define FIFO_PATH "/var/tmp/log_server_fifo"

#define DIAGNOSTICS_TIMEOUT 20 // seconds

#define BUF_SIZE 1024
char buf[BUF_SIZE];

volatile sig_atomic_t running = 1;
volatile sig_atomic_t received_sigterm = 0;
volatile sig_atomic_t received_sigint = 0;
volatile sig_atomic_t received_sigalrm = 0;
volatile sig_atomic_t received_sigusr1 = 0;
volatile sig_atomic_t received_sighup = 0;

struct statistics
{
    size_t msg_count;
    size_t msg_length_total;
    size_t alarms_count;
};

struct statistics stats;

void signal_handler(int sig)
{
    if (sig == SIGTERM)
    {
        received_sigterm = 1;
        running = 0;
    }
    else if (sig == SIGINT)
    {
        received_sigint = 1;
        running = 0;
    }
    else if (sig == SIGALRM)
    {
        received_sigalrm = 1;
    }
    else if (sig == SIGUSR1)
    {
        received_sigusr1 = 1;
    }
    else if (sig == SIGHUP)
    {
        received_sighup = 1;
    }
}

void setup_signals()
{
    struct sigaction sa = {.sa_handler = signal_handler};
    if (sigaction(SIGTERM, &sa, NULL) < 0)
    {
        fprintf(stderr, "Error in sigaction SIGTERM\n");
        exit(EXIT_FAILURE);
    }
    if (sigaction(SIGINT, &sa, NULL) < 0)
    {
        fprintf(stderr, "Error in sigaction SIGINT\n");
        exit(EXIT_FAILURE);
    }
    if (sigaction(SIGALRM, &sa, NULL) < 0)
    {
        fprintf(stderr, "Error in sigaction SIGALRM\n");
        exit(EXIT_FAILURE);
    }
    if (sigaction(SIGUSR1, &sa, NULL) < 0)
    {
        fprintf(stderr, "Error in sigaction SIGUSR1\n");
        exit(EXIT_FAILURE);
    }
    if (sigaction(SIGHUP, &sa, NULL) < 0)
    {
        fprintf(stderr, "Error in sigaction SIGHUP\n");
        exit(EXIT_FAILURE);
    }

    signal(SIGQUIT, SIG_IGN);
}

void daemonize()
{
    pid_t pid, sid;

    pid = fork();
    if (pid < 0)
    {
        fprintf(stderr, "Error in fork 1\n");
        exit(EXIT_FAILURE);
    }
    if (pid > 0)
    {
        exit(EXIT_SUCCESS);
    }

    umask(0);

    sid = setsid();
    if (sid < 0)
    {
        fprintf(stderr, "Error in setsid\n");
        exit(EXIT_FAILURE);
    }

    pid = fork();
    if (pid < 0)
    {
        fprintf(stderr, "Error in fork 2\n");
        exit(EXIT_FAILURE);
    }
    if (pid > 0)
    {
        exit(EXIT_SUCCESS);
    }

    if (chdir("/") < 0)
    {
        fprintf(stderr, "Error in chdir\n");
        exit(EXIT_FAILURE);
    }

    // stdin -> /dev/null
    if (close(STDIN_FILENO) < 0)
    {
        fprintf(stderr, "Error in close STDIN_FILENO\n");
        exit(EXIT_FAILURE);
    }
    if (open("/dev/null", O_RDONLY) < 0)
    {
        fprintf(stderr, "Error in open /dev/null\n");
        exit(EXIT_FAILURE);
    }

    // stdout -> log_file
    if (close(STDOUT_FILENO) < 0)
    {
        fprintf(stderr, "Error in close STDOUT_FILENO\n");
        exit(EXIT_FAILURE);
    }
    if (open(log_file, O_WRONLY | O_CREAT | O_APPEND, 0644) < 0)
    {
        fprintf(stderr, "Error in open %s\n", log_file);
        exit(EXIT_FAILURE);
    }

    // stderr -> log_file
    if (dup2(STDOUT_FILENO, STDERR_FILENO) < 0)
    {
        fprintf(stderr, "Error in dup2 stderr\n");
        exit(EXIT_FAILURE);
    }

    setlinebuf(stdout);
    setlinebuf(stderr);
}

void create_fifo()
{
    if (mkfifo(FIFO_PATH, 0600) < 0)
    {
        if (errno == EEXIST)
        {
            struct stat st;
            if (stat(FIFO_PATH, &st) < 0)
            {
                fprintf(stderr, "Error in stat\n");
                exit(EXIT_FAILURE);
            }
            if (!S_ISFIFO(st.st_mode))
            {
                fprintf(stderr, "Error: %s exists but is not a FIFO.\n", FIFO_PATH);
                exit(EXIT_FAILURE);
            }
        }
        else
        {
            fprintf(stderr, "Error in mkfifo\n");
            exit(EXIT_FAILURE);
        }
    }
}

void print_statistics()
{
    printf("Statistics:\n\tmessages count = %zu\n\tmessages total length = %zu\n\talarms count = %zu\n", stats.msg_count, stats.msg_length_total, stats.alarms_count);
}

void check_sigalrm_sigusr1_sighup()
{
    if (received_sigalrm)
    {
        printf("Diagnostics message: waiting for data\n");
        ++stats.alarms_count;
        received_sigalrm = 0;
        alarm(DIAGNOSTICS_TIMEOUT);
    }
    if (received_sigusr1)
    {
        print_statistics();
        received_sigusr1 = 0;
    }
    if (received_sighup)
    {
        if (mode == foreground)
        {
            printf("Daemonizing\n");
            mode = background;
            daemonize();
            printf("Daemonization requested by SIGHUP\n");
            print_statistics();
            alarm(DIAGNOSTICS_TIMEOUT); // schedule alarm for new (daemonized) process
        }
    }
}

int main(int argc, char *argv[])
{
    static struct option long_options[] = {
        {"mode", required_argument, 0, 'm'},
        {"log-file", required_argument, 0, 'l'},
        {0, 0, 0, 0}};

    int opt;
    int option_index = 0;

    while ((opt = getopt_long(argc, argv, "m:l", long_options, &option_index)) != -1)
    {
        if (opt == 'm')
        {
            if (strcmp(optarg, "background") == 0)
            {
                mode = background;
            }
        }
        else if (opt == 'l')
        {
            log_file = optarg;
        }
        else
        {
            fprintf(stderr, "Usage: %s --mode=foreground|background --log-file=...\n", argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (mode == background)
    {
        daemonize();
    }

    setup_signals();
    create_fifo();
    alarm(DIAGNOSTICS_TIMEOUT);

    while (running)
    {
        if (received_sigterm)
        {
            printf("Received SIGTERM before opening FIFO, stopping now\n");
            break;
        }
        if (received_sigint)
        {
            printf("Received SIGINT before opening FIFO, stopping now\n");
            break;
        }

        int data_exist = 0;
        int ended_with_newline = 0;

        int fifo_fd = open(FIFO_PATH, O_RDONLY);
        if (fifo_fd < 0)
        {
            if (errno == EINTR)
            {
                if (received_sigterm)
                {
                    printf("Received SIGTERM while opening FIFO, stopping now\n");
                    break;
                }
                else if (received_sigint)
                {
                    printf("Received SIGINT while opening FIFO, stopping now\n");
                    break;
                }
                else if (received_sigalrm || received_sigusr1 || received_sighup)
                {
                    check_sigalrm_sigusr1_sighup();
                    continue; // retry open
                }
                else
                {
                    fprintf(stderr, "Received unexpected signal in open\n");
                    exit(EXIT_FAILURE);
                }
            }
            else
            {
                fprintf(stderr, "Error opening FIFO\n");
                exit(EXIT_FAILURE);
            }
        }
        else
        {
            // open was successful
            check_sigalrm_sigusr1_sighup();
        }

        ++stats.msg_count;

        while (true)
        {
            if (received_sigterm)
            {
                printf("Received SIGTERM between reads to FIFO (or before first read but after open), stopping now\n");
                break;
            }
            if (received_sigint)
            {
                printf("Received SIGINT between reads to FIFO (or before first read but after open), reading to the end, then stopping\n");
                received_sigint = 0;
            }

            ssize_t bytes_read = read(fifo_fd, buf, BUF_SIZE - 1);
            if (bytes_read == -1)
            {
                if (errno == EINTR)
                {
                    if (received_sigterm)
                    {
                        printf("Received SIGTERM while reading from FIFO, stopping now\n");
                        break;
                    }
                    else if (received_sigint)
                    {
                        printf("Received SIGINT while reading from FIFO, continuing reading to the end of FIFO, then stopping\n");
                        received_sigint = 0;
                        continue;
                    }
                    else if (received_sigalrm || received_sigusr1 || received_sighup)
                    {
                        check_sigalrm_sigusr1_sighup();
                        continue; // retry read
                    }
                    else
                    {
                        fprintf(stderr, "Received unexpected signal in read\n");
                        exit(EXIT_FAILURE);
                    }
                }
                else
                {
                    fprintf(stderr, "Error reading from FIFO\n");
                    exit(EXIT_FAILURE);
                }
            } else {
                // read was successful
                check_sigalrm_sigusr1_sighup();
            }
            if (bytes_read == 0)
            {
                if (data_exist && !ended_with_newline)
                {
                    printf("\n");
                }
                break;
            }
            data_exist = 1;
            ended_with_newline = (buf[bytes_read - 1] == '\n');
            buf[bytes_read] = '\0';
            printf("%s", buf);

            stats.msg_length_total += bytes_read;
        }

        if (close(fifo_fd) < 0)
        {
            fprintf(stderr, "Error closing FIFO\n");
            exit(EXIT_FAILURE);
        }
    }

    print_statistics();
    if (remove(FIFO_PATH) < 0)
    {
        fprintf(stderr, "Error deleting FIFO\n");
        exit(EXIT_FAILURE);
    }
    exit(EXIT_SUCCESS);
}