#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "ws2_32.lib")

#define PORT 8080
#define BUFFER_SIZE 32768

// Cross-platform popen/pclose untuk Windows
#define popen _popen
#define pclose _pclose

// Global buffer untuk response
char response_buffer[BUFFER_SIZE];

// Function prototypes
const char* detect_platform(const char* url);
void extract_video_id(const char* url, char* video_id);
char* get_title(const char* url);
char* get_youtube_formats(const char* url);
void serve_file(SOCKET client_socket, const char* filename);
void handle_download(SOCKET client_socket, const char* url, const char* format_id);
char* exec_command(const char* cmd);

// Utility: Execute command and return output
char* exec_command(const char* cmd) {
    FILE* fp = popen(cmd, "r");
    if (!fp) return NULL;
    
    static char output[BUFFER_SIZE];
    size_t total = 0;
    
    // Baca semua line
    while (fgets(output + total, sizeof(output) - total, fp) && total < sizeof(output) - 1) {
        total = strlen(output);
    }
    
    pclose(fp);
    return output;
}

// Detect platform dari URL pakai strstr (lebih simple)
const char* detect_platform(const char* url) {
    if (strstr(url, "youtube.com/watch") || strstr(url, "youtu.be/")) {
        return "youtube";
    }
    if (strstr(url, "tiktok.com/")) {
        return "tiktok";
    }
    if (strstr(url, "instagram.com/reel/") || strstr(url, "instagram.com/p/")) {
        return "instagram";
    }
    if (strstr(url, "facebook.com/")) {
        return "facebook";
    }
    return "unknown";
}

// Get YouTube video ID
void extract_video_id(const char* url, char* video_id) {
    const char* v = strstr(url, "v=");
    const char* be = strstr(url, "youtu.be/");
    
    if (v) {
        sscanf(v + 2, "%[^&\n]", video_id);
    } else if (be) {
        sscanf(be + 9, "%[^?\n]", video_id);
    } else {
        strcpy(video_id, "unknown");
    }
}

// Ambil judul dari URL (dummy implementation)
char* get_title(const char* url) {
    const char* platform = detect_platform(url);
    if (strcmp(platform, "youtube") == 0) {
        return "YouTube Video (Use yt-dlp for real title)";
    } else if (strcmp(platform, "tiktok") == 0) {
        return "TikTok Video";
    } else if (strcmp(platform, "instagram") == 0) {
        return "Instagram Reel";
    } else if (strcmp(platform, "facebook") == 0) {
        return "Facebook Video";
    }
    return "Unknown Content";
}

// Get YouTube formats REALTIME dengan yt-dlp
char* get_youtube_formats(const char* url) {
    // Build command yt-dlp
    char cmd[2048];
    sprintf(cmd, "yt-dlp.exe --no-warnings --list-formats --print \"%%(format_id)s|%%(ext)s|%%(resolution)s|%%(filesize_approx)s|%%(vcodec)s|%%(acodec)s\" \"%s\" 2>nul", url);
    
    char* output = exec_command(cmd);
    if (!output || strlen(output) < 10) {
        return NULL;
    }
    
    // Build JSON response
    sprintf(response_buffer,
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "\r\n"
        "["
    );
    
    // Parse setiap line
    char* line = strtok(output, "\n");
    int first = 1;
    while (line) {
        char format_id[32], ext[16], resolution[32], size[32], vcodec[64], acodec[64];
        if (sscanf(line, "%31[^|]|%15[^|]|%31[^|]|%31[^|]|%63[^|]|%63s", format_id, ext, resolution, size, vcodec, acodec) == 6) {
            // Hanya tampilkan format yang memiliki resolusi valid
            if (strcmp(resolution, "-") != 0 && strlen(resolution) > 2) {
                if (!first) strcat(response_buffer, ",");
                first = 0;
                
                char quality_label[256];
                int size_mb = atoi(size) / (1024 * 1024);
                if (size_mb == 0) size_mb = 1; // Minimal 1MB
                
                // Format tampilan
                if (strstr(resolution, "audio only")) {
                    sprintf(quality_label, "🎵 Audio Only");
                } else if (strstr(resolution, "video only")) {
                    sprintf(quality_label, "🎥 Video Only (%s)", resolution);
                } else {
                    sprintf(quality_label, "%s", resolution);
                }
                
                sprintf(response_buffer + strlen(response_buffer),
                    "{\"format_id\":\"%s\",\"ext\":\"%s\",\"quality\":\"%s\",\"size\":\"%d MB\"}",
                    format_id, ext, quality_label, size_mb
                );
            }
        }
        line = strtok(NULL, "\n");
    }
    
    // Jika tidak ada format, pakai format default
    if (first) {
        strcat(response_buffer,
            "{\"format_id\":\"best\",\"ext\":\"mp4\",\"quality\":\"Best Available\",\"size\":\"? MB\"}"
        );
    }
    
    strcat(response_buffer, "]");
    return response_buffer;
}

// Serve static file
void serve_file(SOCKET client_socket, const char* filename) {
    char path[512];
    sprintf(path, "static/%s", filename);
    
    FILE* file = fopen(path, "rb");
    if (!file) {
        const char* not_found = 
            "HTTP/1.1 404 Not Found\r\n"
            "Content-Type: text/html\r\n"
            "\r\n"
            "<h1>404 - Not Found</h1>";
        send(client_socket, not_found, strlen(not_found), 0);
        return;
    }
    
    // Get file size
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    
    // Build header
    char header[1024];
    const char* content_type = strstr(filename, ".html") ? "text/html" : 
                               strstr(filename, ".js") ? "application/javascript" : "text/plain";
    sprintf(header, 
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n"
        "\r\n",
        content_type, size
    );
    send(client_socket, header, strlen(header), 0);
    
    // Send file content
    char buffer[1024];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        send(client_socket, buffer, bytes, 0);
    }
    fclose(file);
}

// Download video dan serve directly
void handle_download(SOCKET client_socket, const char* url, const char* format_id) {
    char cmd[2048];
    char temp_path[MAX_PATH];
    
    // Buat temp file
    GetTempPathA(MAX_PATH, temp_path);
    strcat(temp_path, "video_download.mp4");
    
    // Build download command
    sprintf(cmd, "yt-dlp.exe -f %s --no-playlist -o \"%s\" --no-warnings \"%s\" 2>nul", 
            format_id, temp_path, url);
    
    // Download (blocking, nanti bisa di-async)
    int result = system(cmd);
    
    if (result != 0 || GetFileAttributesA(temp_path) == INVALID_FILE_ATTRIBUTES) {
        const char* error = 
            "HTTP/1.1 500 Internal Server Error\r\n"
            "Content-Type: text/plain\r\n"
            "\r\n"
            "Download failed";
        send(client_socket, error, strlen(error), 0);
        return;
    }
    
    // Get file size
    HANDLE hFile = CreateFileA(temp_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        const char* error = 
            "HTTP/1.1 500 Internal Server Error\r\n"
            "Content-Type: text/plain\r\n"
            "\r\n"
            "File not found after download";
        send(client_socket, error, strlen(error), 0);
        return;
    }
    
    DWORD file_size = GetFileSize(hFile, NULL);
    CloseHandle(hFile);
    
    // Send headers
    char header[1024];
    sprintf(header,
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: video/mp4\r\n"
        "Content-Length: %lu\r\n"
        "Content-Disposition: attachment; filename=\"video.mp4\"\r\n"
        "\r\n",
        file_size
    );
    send(client_socket, header, strlen(header), 0);
    
    // Send file
    FILE* file = fopen(temp_path, "rb");
    char buffer[4096];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        send(client_socket, buffer, bytes, 0);
    }
    fclose(file);
    
    // Clean up
    DeleteFileA(temp_path);
}

// Handle client request
DWORD WINAPI handle_client(LPVOID arg) {
    SOCKET client_socket = (SOCKET)arg;
    
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';
        
        // Parse request line
        char method[16], path[1024], protocol[16];
        sscanf(buffer, "%s %s %s", method, path, protocol);
        
        // CORS preflight
        if (strcmp(method, "OPTIONS") == 0) {
            const char* cors_response = 
                "HTTP/1.1 204 No Content\r\n"
                "Access-Control-Allow-Origin: *\r\n"
                "Access-Control-Allow-Methods: POST, GET, OPTIONS, HEAD\r\n"
                "Access-Control-Allow-Headers: Content-Type\r\n"
                "\r\n";
            send(client_socket, cors_response, strlen(cors_response), 0);
        }
        // API detect
        else if (strcmp(path, "/api/detect") == 0 && strcmp(method, "POST") == 0) {
            char* body = strstr(buffer, "\r\n\r\n");
            if (body) {
                body += 4;
                // Extract URL dari {"url":"..."}
                char url[1024];
                sscanf(body, "{\"url\":\"%1023[^\"]\"}", url);
                
                char* response = malloc(2048);
                sprintf(response,
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/json\r\n"
                    "Access-Control-Allow-Origin: *\r\n"
                    "\r\n"
                    "{\"status\":\"ok\",\"platform\":\"%s\",\"title\":\"%s\",\"url\":\"%s\"}",
                    detect_platform(url), get_title(url), url
                );
                send(client_socket, response, strlen(response), 0);
                free(response);
            }
        }
        // YouTube formats
        else if (strstr(path, "/api/youtube/info") && strcmp(method, "GET") == 0) {
            char url[1024];
            sscanf(strstr(path, "url=") + 4, "%1023[^&\n]", url);
            
            char* response = get_youtube_formats(url);
            if (response) {
                send(client_socket, response, strlen(response), 0);
            } else {
                const char* error = 
                    "HTTP/1.1 500 Internal Server Error\r\n"
                    "Content-Type: application/json\r\n"
                    "\r\n"
                    "{\"error\":\"Failed to get video info. Pastikan yt-dlp.exe ada dan URL valid.\"}";
                send(client_socket, error, strlen(error), 0);
            }
        }
        // Download endpoint
        else if (strstr(path, "/api/download") && strcmp(method, "GET") == 0) {
            char url[1024], format_id[32];
            char* url_param = strstr(path, "url=");
            char* format_param = strstr(path, "format=");
            
            if (url_param && format_param) {
                sscanf(url_param + 4, "%1023[^&\n]", url);
                sscanf(format_param + 7, "%31[^&\n]", format_id);
                
                // URL decode sederhana
                char* p = url;
                while (*p) {
                    if (*p == '%' && *(p+1) == '3' && *(p+2) == 'A') { // %3A = :
                        *p = ':';
                        memmove(p+1, p+3, strlen(p+3)+1);
                    } else if (*p == '%' && *(p+1) == '2' && *(p+2) == 'F') { // %2F = /
                        *p = '/';
                        memmove(p+1, p+3, strlen(p+3)+1);
                    }
                    p++;
                }
                
                handle_download(client_socket, url, format_id);
            }
        }
        // Static files
        else if (strcmp(path, "/") == 0) {
            serve_file(client_socket, "index.html");
        } else if (strcmp(path, "/youtube.html") == 0) {
            serve_file(client_socket, "youtube.html");
        } else if (strcmp(path, "/script.js") == 0) {
            serve_file(client_socket, "script.js");
        }
        // 404
        else {
            const char* not_found = 
                "HTTP/1.1 404 Not Found\r\n"
                "Content-Type: text/html\r\n"
                "\r\n"
                "<h1>Page Not Found</h1>";
            send(client_socket, not_found, strlen(not_found), 0);
        }
    }
    
    closesocket(client_socket);
    return 0;
}

// Main server loop
int main() {
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("WSAStartup failed\n");
        return 1;
    }
    
    SOCKET server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        printf("Socket creation failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }
    
    // Reuse address
    BOOL opt = TRUE;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));
    
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);
    
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("Bind failed: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }
    
    if (listen(server_socket, 10) == SOCKET_ERROR) {
        printf("Listen failed: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }
    
    printf("🚀 Server listening on http://localhost:%d\n", PORT);
    printf("📺 YouTube integration: ACTIVE\n");
    printf("📂 yt-dlp.exe must be in same folder as server.exe\n");
    printf("🔧 FFmpeg required for some formats\n");
    
    while (1) {
        SOCKET client_socket = accept(server_socket, NULL, NULL);
        if (client_socket == INVALID_SOCKET) {
            printf("Accept failed: %d\n", WSAGetLastError());
            continue;
        }
        
        // Create thread untuk handle client
        HANDLE thread = CreateThread(NULL, 0, handle_client, (LPVOID)client_socket, 0, NULL);
        if (thread == NULL) {
            printf("CreateThread failed: %d\n", GetLastError());
            closesocket(client_socket);
        } else {
            CloseHandle(thread);
        }
    }
    
    closesocket(server_socket);
    WSACleanup();
    return 0;
}