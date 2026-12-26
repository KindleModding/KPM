#include "kpm.h"
#include "common/kpm_test_common.h"
#include "common/kpm_test_io.h"
#include <arpa/inet.h>
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

// Promises 1000 bytes for every request, but hangs up after 7
static pid_t start_truncating_server(int* port)
{
    int server = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in address = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t length = sizeof(address);
    assert(bind(server, (struct sockaddr*) &address, length) == 0);
    assert(listen(server, 1) == 0);
    assert(getsockname(server, (struct sockaddr*) &address, &length) == 0);
    *port = ntohs(address.sin_port);

    pid_t pid = fork();
    assert(pid != -1);
    if (pid == 0)
    {
        for (;;)
        {
            int client = accept(server, NULL, NULL);
            char request[4096];
            read(client, request, sizeof(request));
            dprintf(client, "HTTP/1.1 200 OK\r\nContent-Length: 1000\r\nConnection: close\r\n\r\npartial");
            close(client);
        }
    }
    close(server);
    return pid;
}

int main(int argc, char* argv[])
{
    KPM kpm = initialise_kpm();
    int port;
    pid_t server = start_truncating_server(&port);

    char sql[1024];
    snprintf(sql, sizeof(sql),
        "INSERT OR REPLACE INTO repositories VALUES ('test', 'http://127.0.0.1:%i/manifest.json', 'Test', 'Test');"
        "INSERT OR REPLACE INTO packages VALUES ('test', 'truncated', 'Truncated', 'Test', 'Test');"
        "INSERT OR REPLACE INTO artifacts VALUES ('test', 'truncated', 'truncated.kpkg', 1, 0, 0);", port);
    assert(sqlite3_exec(kpm.db, sql, NULL, NULL, NULL) == SQLITE_OK);

    InstallTarget target = { .repository = "test", .id = "truncated", .version = NULL };
    KPMResult result = KPM_InstallPackages(&kpm, 1, &target, &kpm_io);

    kill(server, SIGKILL);
    waitpid(server, NULL, 0);
    KPM_RemoveRepository(&kpm, "test");
    KPM_Cleanup(&kpm);

    assert(result == KPM_CURL_ERROR);
    assert(access("./packages/tmp/truncated.kpkg", F_OK) != 0);
}
