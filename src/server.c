
#define main simulator_menu_main
#include "main.c"
#undef main

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdarg.h>
#include <ctype.h>
#include <stdlib.h>

int PORT = 8080;
#define REQUEST_SIZE 8192
#define RESPONSE_SIZE 50000

/* ---------- RESPONSE HELPERS ---------- */

void send_all(int client, const char *data) {
    int length = strlen(data);
    int sent = 0;

    while (sent < length) {
        int n = send(client, data + sent, length - sent, 0);
        if (n <= 0) break;
        sent += n;
    }
}

void send_json(int client, const char *json) {
    char header[256];

    snprintf(header, sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n",
        strlen(json));

    send_all(client, header);
    send_all(client, json);
}

void send_message(int client, int ok, const char *message) {
    char json[2048];
    snprintf(json, sizeof(json),
        "{\"ok\":%s,\"message\":\"%s\"}",
        ok ? "true" : "false", message);
    send_json(client, json);
}

void appendf(char *buffer, int *position,
             const char *format, ...) {
    va_list args;
    va_start(args, format);

    int written = vsnprintf(
        buffer + *position,
        RESPONSE_SIZE - *position,
        format, args);

    va_end(args);

    if (written > 0) *position += written;
}

void append_json_string(char *buffer, int *position,
                        const char *value) {
    appendf(buffer, position, "\"");

    for (int i = 0; value[i] != '\0'; i++) {
        unsigned char c = (unsigned char)value[i];

        if (c == '"' || c == '\\') {
            appendf(buffer, position, "\\%c", c);
        } else if (c == '\n') {
            appendf(buffer, position, "\\n");
        } else if (c == '\r') {
            appendf(buffer, position, "\\r");
        } else if (c < 32) {
            appendf(buffer, position, " ");
        } else {
            appendf(buffer, position, "%c", c);
        }
    }

    appendf(buffer, position, "\"");
}

/* ---------- FORM DATA DECODING ---------- */

void url_decode(char *text) {
    char *source = text;
    char *destination = text;

    while (*source) {
        if (*source == '+') {
            *destination++ = ' ';
            source++;
        } else if (*source == '%' &&
                   isxdigit((unsigned char)source[1]) &&
                   isxdigit((unsigned char)source[2])) {
            char hex[3] = {source[1], source[2], '\0'};
            *destination++ = (char)strtol(hex, NULL, 16);
            source += 3;
        } else {
            *destination++ = *source++;
        }
    }

    *destination = '\0';
}

void get_param(char *body, const char *key,
               char *output, int output_size) {
    output[0] = '\0';

    char copy[REQUEST_SIZE];
    snprintf(copy, sizeof(copy), "%s", body);

    char *pair = strtok(copy, "&");

    while (pair != NULL) {
        char *equals = strchr(pair, '=');

        if (equals != NULL) {
            *equals = '\0';

            char name[100];
            char value[1500];

            snprintf(name, sizeof(name), "%s", pair);
            snprintf(value, sizeof(value), "%s", equals + 1);

            url_decode(name);
            url_decode(value);

            if (strcmp(name, key) == 0) {
                snprintf(output, output_size, "%s", value);
                return;
            }
        }

        pair = strtok(NULL, "&");
    }
}

/* ---------- FILE SYSTEM STATE ---------- */

void send_state(int client) {
    char json[RESPONSE_SIZE];
    int position = 0;
    int used_inodes = 0;
    int used_blocks = 0;

    appendf(json, &position,
        "{\"ok\":true,\"inodes\":[");

    int first = 1;

    for (int i = 0; i < MAX_INODES; i++) {
        if (!inode_table[i].is_used) continue;

        used_inodes++;

        if (!first) appendf(json, &position, ",");
        first = 0;

        appendf(json, &position,
            "{\"inode\":%d,\"filename\":",
            i);

        append_json_string(json, &position,
                           directory[i].filename);

        appendf(json, &position,
            ",\"size\":%d,\"permissions\":%d,"
            "\"open\":%s,\"direct\":[",
            inode_table[i].file_size,
            inode_table[i].permissions,
            inode_table[i].is_open ? "true" : "false");

        for (int j = 0; j < DIRECT_POINTERS; j++) {
            appendf(json, &position, "%s%d",
                j == 0 ? "" : ",",
                inode_table[i].direct[j]);
        }

        appendf(json, &position,
    "],\"single\":%d,\"double\":%d,\"triple\":%d,"
    "\"mapping\":[",
    inode_table[i].single_indirect,
    inode_table[i].double_indirect,
    inode_table[i].triple_indirect);

int logical_count =
    (inode_table[i].file_size + BLOCK_SIZE - 1) / BLOCK_SIZE;

for (int logical = 0; logical < logical_count; logical++) {
    int physical = get_data_block(&inode_table[i], logical, 0);

    appendf(json, &position, "%s{\"logical\":%d,\"physical\":%d}",
        logical == 0 ? "" : ",",
        logical, physical);
}

appendf(json, &position, "]}");
    }

    appendf(json, &position, "],\"directory\":[");

    first = 1;

    for (int i = 0; i < MAX_INODES; i++) {
        if (!directory[i].is_used) continue;

        if (!first) appendf(json, &position, ",");
        first = 0;

        appendf(json, &position, "{\"name\":");
        append_json_string(json, &position,
                           directory[i].filename);

        appendf(json, &position,
            ",\"inode\":%d}",
            directory[i].inode_number);
    }

    appendf(json, &position, "],\"blocks\":[");

    first = 1;

    for (int i = 0; i < MAX_BLOCKS; i++) {
        if (!block_used[i]) continue;

        used_blocks++;

        if (!first) appendf(json, &position, ",");
        first = 0;

        appendf(json, &position,
            "{\"id\":%d,\"used\":true,\"type\":\"%s\"}",
            i,
            block_is_pointer[i] ? "pointer" : "data");
    }

    appendf(json, &position,
        "],\"totals\":{\"inodes\":%d,"
        "\"usedInodes\":%d,\"blocks\":%d,"
        "\"usedBlocks\":%d,\"freeBlocks\":%d}}",
        MAX_INODES, used_inodes,
        MAX_BLOCKS, used_blocks,
        MAX_BLOCKS - used_blocks);

    send_json(client, json);
}

/* ---------- FILE CONTENT READING ---------- */

void send_file_content(int client, int index) {
    char content[MAX_CONTENT + 1];
    int position = 0;

    for (int i = 0; i < inode_table[index].file_size; i++) {
        int logical = i / BLOCK_SIZE;
        int offset = i % BLOCK_SIZE;

        int block = get_data_block(
            &inode_table[index], logical, 0);

        if (block == -1) {
            send_message(client, 0, "File block missing");
            return;
        }

        content[position++] = data_blocks[block][offset];
    }

    content[position] = '\0';

    char json[RESPONSE_SIZE];
    int p = 0;

    appendf(json, &p, "{\"ok\":true,\"content\":");
    append_json_string(json, &p, content);
    appendf(json, &p, "}");

    send_json(client, json);
}

/* ---------- API OPERATIONS ---------- */

void handle_api(int client, const char *path, char *body) {
    char filename[MAX_FILENAME];
    char content[MAX_CONTENT];
    char new_name[MAX_FILENAME];

    get_param(body, "filename", filename, sizeof(filename));
    get_param(body, "content", content, sizeof(content));
    get_param(body, "newName", new_name, sizeof(new_name));

    if (strcmp(path, "/api/state") == 0) {
        send_state(client);
        return;
    }

    if (strcmp(path, "/api/create") == 0) {
        if (!filename[0] || find_file(filename) != -1) {
            send_message(client, 0, "Invalid or existing filename");
            return;
        }

        int index = -1;

        for (int i = 0; i < MAX_INODES; i++) {
            if (!inode_table[i].is_used) {
                index = i;
                break;
            }
        }

        if (index == -1) {
            send_message(client, 0, "No free inodes available");
            return;
        }

        inode_table[index].is_used = 1;

        if (!write_file_data(&inode_table[index], content)) {
            inode_table[index].is_used = 0;
            send_message(client, 0, "Unable to allocate data blocks");
            return;
        }

        strcpy(directory[index].filename, filename);
        directory[index].inode_number = index;
        directory[index].is_used = 1;

        send_message(client, 1, "File created successfully");
        return;
    }

    int index = find_file(filename);

    if (index == -1) {
        send_message(client, 0, "File not found");
        return;
    }

    if (strcmp(path, "/api/open") == 0) {
        inode_table[index].is_open = 1;
        send_message(client, 1, "File opened successfully");
    }

    else if (strcmp(path, "/api/close") == 0) {
        inode_table[index].is_open = 0;
        send_message(client, 1, "File closed successfully");
    }

    else if (strcmp(path, "/api/read") == 0) {
        if (!inode_table[index].is_open) {
            send_message(client, 0, "Open the file first");
            return;
        }

        send_file_content(client, index);
    }

    else if (strcmp(path, "/api/write") == 0) {
        if (!inode_table[index].is_open) {
            send_message(client, 0, "Open the file first");
            return;
        }

        if (write_file_data(&inode_table[index], content)) {
            send_message(client, 1, "File updated successfully");
        } else {
            send_message(client, 0, "Unable to write file");
        }
    }

    else if (strcmp(path, "/api/delete") == 0) {
        free_inode_blocks(&inode_table[index]);

        inode_table[index].is_used = 0;
        inode_table[index].is_open = 0;
        inode_table[index].file_size = 0;

        directory[index].is_used = 0;
        directory[index].filename[0] = '\0';

        send_message(client, 1, "File deleted successfully");
    }

    else if (strcmp(path, "/api/rename") == 0) {
        if (!new_name[0] || find_file(new_name) != -1) {
            send_message(client, 0, "Invalid or existing new filename");
            return;
        }

        strcpy(directory[index].filename, new_name);
        send_message(client, 1, "File renamed successfully");
    }

    else {
        send_message(client, 0, "Unknown API operation");
    }
}

/* ---------- HTTP REQUEST HANDLING ---------- */

void handle_client(int client) {
    char request[REQUEST_SIZE];
    int received = 0;

    while (received < REQUEST_SIZE - 1) {
        int n = recv(client, request + received,
                     REQUEST_SIZE - 1 - received, 0);

        if (n <= 0) {
            close(client);
            return;
        }

        received += n;
        request[received] = '\0';

        if (strstr(request, "\r\n\r\n") != NULL) break;
    }

    char *header_end = strstr(request, "\r\n\r\n");

    if (header_end == NULL) {
        close(client);
        return;
    }

    int header_length = (int)(header_end + 4 - request);
    int content_length = 0;

    char *length_header = strstr(request, "Content-Length:");

    if (length_header != NULL) {
        content_length = atoi(length_header + 15);
    }

    while (received < header_length + content_length &&
           received < REQUEST_SIZE - 1) {
        int n = recv(client, request + received,
                     REQUEST_SIZE - 1 - received, 0);

        if (n <= 0) break;

        received += n;
        request[received] = '\0';
    }

    char method[16] = "";
    char path[256] = "";
sscanf(request, "%15s %255s", method, path);
char *query_string = strchr(path, '?');
if (query_string != NULL) {
    *query_string = '\0';
}
    sscanf(request, "%15s %255s", method, path);

    char *body = request + header_length;
fprintf(stderr, "DEBUG: method=[%s], path=[%s]\n", method, path);

    if (strcmp(method, "OPTIONS") == 0) {
        send_message(client, 1, "Ready");
    }

    else if (strcmp(method, "GET") == 0 &&
             strcmp(path, "/api/state") == 0) {
        send_state(client);
    }

    else if (strcmp(method, "POST") == 0) {
        handle_api(client, path, body);
    }

    else {
        send_message(client, 0, "Unknown request");
    }

    close(client);
}

/* ---------- SERVER MAIN ---------- */

int main(void) {
    const char *port_env = getenv("PORT");

    if (port_env != NULL && *port_env != '\0') {
        int requested_port = atoi(port_env);
        if (requested_port > 0 && requested_port <= 65535) {
            PORT = requested_port;
        }
    }

    int server_fd;
    struct sockaddr_in address;

    initialize_filesystem();

    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd < 0) {
        perror("Socket creation failed");
        return 1;
    }

    int option = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
               &option, sizeof(option));

    memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) < 0) {
        perror("Port binding failed");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 10) < 0) {
        perror("Listen failed");
        close(server_fd);
        return 1;
    }

    printf("\n====================================\n");
    printf("       INODE FILE SYSTEM SERVER\n");
    printf("====================================\n");
    printf("Server running at http://127.0.0.1:%d\n", PORT);
    printf("Keep this terminal running.\n\n");

    while (1) {
        int client = accept(server_fd, NULL, NULL);

        if (client >= 0) {
            handle_client(client);
        }
    }

    close(server_fd);
    return 0;
}
