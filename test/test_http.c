/* Windows integration test. Only the loopback listener below receives traffic. */
#include <winsock2.h>
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tui/page.h"
#include "app/picture.h"
#include "platform/http.h"

static volatile LONG images;

static SOCKET listener;
static volatile LONG requests, invalid, unexpected;
static HANDLE stop;

static DWORD WINAPI serve(void *unused)
{
    (void)unused;
    SOCKET delayed = INVALID_SOCKET;
    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
        fd_set reads;
        FD_ZERO(&reads);
        FD_SET(listener, &reads);
        struct timeval tick = {0, 100000};
        if (select(0, &reads, NULL, NULL, &tick) <= 0) continue;
        SOCKET client = accept(listener, NULL, NULL);
        if (client == INVALID_SOCKET) break;
        DWORD timeout = 3000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof(timeout));
        char buf[2048] = {0};
        size_t len = 0;
        while (len + 1 < sizeof(buf) && !strstr(buf, "\r\n\r\n")) {
            int n = recv(client, buf + len, (int)(sizeof(buf) - len - 1), 0);
            if (n <= 0) break;
            len += (size_t)n;
        }
        if (!strncmp(buf, "GET /tile?x=1 ", 14) || !strncmp(buf, "GET /large ", 11)) {
            LONG index = InterlockedIncrement(&images);
            static const unsigned char bmp[70] = {
                'B',      'M',       70,        [10] = 54,  [14] = 40, [18] = 2, [22] = 2,
                [26] = 1, [28] = 24, [34] = 16, [54] = 255, 0,         0,        255,
                255,      255,       0,         0,          [62] = 0,  0,        255,
                0,        255,       0,         0,          0};
            const char *header =
                index == 1 ? "HTTP/1.1 404 Missing\r\nContent-Length: 0\r\n\r\n"
                : buf[5] == 'l'
                    ? "HTTP/1.1 200 OK\r\nContent-Length: 8388609\r\n\r\n"
                    : "HTTP/1.1 200 OK\r\nContent-Length: 70\r\nConnection: close\r\n\r\n";
            send(client, header, (int)strlen(header), 0);
            if (index != 1) send(client, (const char *)bmp, sizeof bmp, 0);
            closesocket(client);
            continue;
        }
        InterlockedIncrement(&requests);
        if (strncmp(buf, "HEAD /", 6)) InterlockedIncrement(&invalid);
        const char *response = "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n";
        if (!strncmp(buf + 6, "dead ", 5))
            response = "HTTP/1.1 404 Missing\r\nConnection: close\r\n\r\n";
        else if (!strncmp(buf + 6, "go ", 3))
            response = "HTTP/1.1 302 Found\r\nLocation: /ok\r\nConnection: close\r\n\r\n";
        else if (!strncmp(buf + 6, "loop ", 5))
            response = "HTTP/1.1 302 Found\r\nLocation: /loop\r\nConnection: close\r\n\r\n";
        else if (!strncmp(buf + 6, "slow ", 5)) {
            /* Hold the response until the test process observes curl's timeout. */
            if (delayed != INVALID_SOCKET) closesocket(delayed);
            delayed = client;
            continue;
        } else if (strncmp(buf + 6, "ok ", 3))
            InterlockedIncrement(&unexpected);
        send(client, response, (int)strlen(response), 0);
        closesocket(client);
    }
    if (delayed != INVALID_SOCKET) closesocket(delayed);
    return 0;
}

/* Leave the first local read unjoined, then replace its source line.
   No wall-clock timing is needed to occupy the last cache slot. */
static int check_image_queue(unsigned port)
{
    Page p = {0};
    Edit doc;
    LONG before = images;
    char source[2048] = "", url[128];
    snprintf(url, sizeof url, "http://127.0.0.1:%u/tile?x=1", port);
    for (int i = 0; i < 32; i++) {
        char line[48];
        snprintf(line, sizeof line, "![local](missing-%d.png)\n\n", i);
        strcat(source, line);
    }
    p.charts.file = "http-queue/note.md";
    if (edit_init(&doc, source, strlen(source)) ||
        !page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 10, 0, 0, 1) || !p.charts.active ||
        !strstr(p.charts.active->source, "missing-0.png"))
        return 11;
    edit_move(&doc, 0, 0);
    edit_move(&doc, strlen("![local](missing-0.png)\n\n"), 1);
    if (edit_replace(&doc, "", 1)) return 12;
    edit_move(&doc, doc.text.len, 0);
    snprintf(source, sizeof source, "![remote](%s)", url);
    if (edit_replace(&doc, source, 2) ||
        !page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 10, 0, 0, 1) || images != before ||
        !picture_remote(&p.view.lines[p.rows[p.cursor].line], doc.text.data, p.charts.requested))
        return 13;
    if (!page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 10, 0, 0, 1) || !p.charts.active ||
        p.charts.active->needed || !p.charts.waiting_for_slot || images != before)
        return 14;
    charts_finish(&p.charts);
    Chart *pending = p.charts.active;
    if (!pending || !pending->manual || strcmp(pending->source, url) ||
        !page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 10, 0, 0, 0) ||
        p.charts.active != pending || !pending->needed || p.charts.requested[0])
        return 15;
    charts_finish(&p.charts);
    if (images != before + 1 || !page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 10, 0, 0, 0) ||
        p.rows[p.cursor].chart != pending || !pending->pixels)
        return 16;
    /* Removing the image and returning to it must not silently fetch it again. */
    if (!page_layout(&p, &doc, VIEW_SOURCE, doc.caret, 80, 10, 0, 0, 1) ||
        !page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 10, 0, 0, 1) ||
        p.rows[p.cursor].chart || p.view.lines[p.rows[p.cursor].line].remote != 1)
        return 17;
    page_free(&p);
    edit_free(&doc);
    return images == before + 1 ? 0 : 18;
}

static int check_images(unsigned port)
{
    char url[4097], source[512];
    snprintf(url, sizeof url, "http://127.0.0.1:%u/tile?x=1", port);
    snprintf(source, sizeof source, "![test](%s)\n\n<img src='%s'>\n\n![no](https://user@host/x)",
             url, url);
    Edit doc;
    Page p = {0};
    if (edit_init(&doc, source, strlen(source)) ||
        !page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 1) || p.charts.thread || images ||
        p.view.count != 5 || p.view.lines[4].remote || !p.view.lines[0].remote ||
        !p.view.lines[2].remote)
        return 1;
    for (int attempt = 1; attempt <= 2; attempt++) {
        if (!picture_remote(p.view.lines, source, p.charts.requested) ||
            strcmp(p.charts.requested, url) ||
            !page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 1) || !p.charts.thread)
            return 2;
        charts_finish(&p.charts);
        if (images != attempt || p.charts.thread || p.charts.requested[0] ||
            !page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 0))
            return 3;
        if (attempt == 1 && (!p.image_error || p.rows[0].chart)) return 4;
    }
    Chart *image = p.rows[0].chart;
    if (!image || p.count < 3 || p.rows[2].chart != image || image->width != 2 ||
        image->height != 2 || !image->pixels || image->pixels[0] != 255 || p.image_error)
        return 5;
    if (!page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 1) || p.charts.thread || images != 2)
        return 6;
    p.charts.generation++;
    if (!page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 1) || p.rows[0].chart ||
        p.charts.thread)
        return 7;
    p.charts.auto_images = 1;
    if (!page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 1) || !p.charts.thread) return 8;
    charts_finish(&p.charts);
    if (images != 3 || !page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 15, 0, 0, 0) || !p.rows[0].chart)
        return 9;
    page_free(&p);
    edit_free(&doc);
    size_t n;
    snprintf(url, sizeof url, "http://127.0.0.1:%u/large", port);
    if (http_image(url, &n) || n || images != 4 || http_image("file:///test", &n)) return 10;
    return 0;
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) return 2;
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int len = sizeof(addr);
    if (bind(listener, (struct sockaddr *)&addr, len) || listen(listener, SOMAXCONN) ||
        getsockname(listener, (struct sockaddr *)&addr, &len))
        return 2;
    stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE thread = CreateThread(NULL, 0, serve, NULL, 0, NULL);
    if (!stop || !thread) return 2;
    unsigned port = ntohs(addr.sin_port);
    int failure = check_images(port);
    if (!failure) failure = check_image_queue(port);
    if (failure) {
        fprintf(stderr, "Remote image step %d, requests %ld\n", failure, images);
        return 4;
    }
    char dir[80], file[112], command[256];
    if (argc == 2 && !strcmp(argv[1], "--desktop")) {
        snprintf(command, sizeof command, ".\\xie-desktop.exe --smoke-remote %u", port);
        if (system(command) || images != 6) {
            fprintf(stderr, "Desktop remote image failure, requests %ld\n", images);
            return 5;
        }
    }
    snprintf(dir, sizeof(dir), "reader-http-%u", port);
    if (!CreateDirectoryA(dir, NULL)) return 2;
    snprintf(file, sizeof(file), "%s/links.md", dir);
    FILE *md = fopen(file, "wb");
    if (!md) return 2;
    for (int i = 0; i < 11; i++) {
        const char *route = i == 1 ? "go" : i == 3 ? "dead" : i == 5 ? "loop" : "ok";
        fprintf(md, "[check](http://127.0.0.1:%u/%s)\n", port, route);
    }
    fprintf(md, "\x60[skip](http://127.0.0.1:%u/ignored)\x60\n", port);
    fprintf(md, "[timeout](http://127.0.0.1:%u/slow)\n", port);
    if (fclose(md)) return 2;
    snprintf(command, sizeof(command), ".\\xie-reader.exe --check-links %s", dir);
    if (system(command) || requests) return 3;
    strcat(command, " --check-external --external-timeout-secs 2");
    FILE *pipe = _popen(command, "rt");
    if (!pipe) return 2;
    char report[4096] = {0};
    size_t bytes = fread(report, 1, sizeof(report) - 1, pipe);
    int rc = _pclose(pipe);
    SetEvent(stop);
    if (WaitForSingleObject(thread, 5000) != WAIT_OBJECT_0) return 2;
    CloseHandle(thread);
    CloseHandle(stop);
    closesocket(listener);
    WSACleanup();
    remove(file);
    RemoveDirectoryA(dir);
    /* 12 destinations, one redirect and five followed redirects on the loop. */
    size_t lines = 0;
    for (size_t i = 0; i < bytes; i++)
        if (report[i] == '\n') lines++;
    if (lines != 3 || rc != 1 || requests != 18 || invalid || unexpected ||
        !strstr(report, ":4: [external] HTTP 404 ") ||
        !strstr(report, ":6: [external] curl error 47 ") ||
        !strstr(report, ":13: [external] curl error 28 ")) {
        fprintf(stderr, "exit=%d requests=%ld invalid=%ld unexpected=%ld\n%s", rc, requests,
                invalid, unexpected, report);
        return 1;
    }
    return 0;
}
