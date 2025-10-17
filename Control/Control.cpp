// Control.cpp
// Compilar: g++ "D:\Repositories\C++\Control\Control.cpp" -o "D:\Repositories\C++\Control\Control.exe" -lxinput -lws2_32


#include <winsock2.h>
#include <ws2tcpip.h>
#include <Xinput.h>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <cmath>
#include <sstream>
#include <iomanip>
#include <map>
#include <vector>
#include <deque>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "Xinput.lib")

// === Utilitários ===
float round1(float v) {
    float r = std::round(v * 10.0f) / 10.0f;
    return (r == -0.0f) ? 0.0f : r;
}

bool changedf(float a, float b, float threshold = 0.1f) {
    return fabs(a - b) > threshold;
}

// === Mapeamento de botões ===
const std::map<WORD, std::string> buttonNames = {
    {XINPUT_GAMEPAD_A, "A"},
    {XINPUT_GAMEPAD_B, "B"},
    {XINPUT_GAMEPAD_X, "X"},
    {XINPUT_GAMEPAD_Y, "Y"},
    {XINPUT_GAMEPAD_DPAD_UP, "DPAD_UP"},
    {XINPUT_GAMEPAD_DPAD_DOWN, "DPAD_DOWN"},
    {XINPUT_GAMEPAD_DPAD_LEFT, "DPAD_LEFT"},
    {XINPUT_GAMEPAD_DPAD_RIGHT, "DPAD_RIGHT"},
    {XINPUT_GAMEPAD_START, "START"},
    {XINPUT_GAMEPAD_BACK, "BACK"},
    {XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"},
    {XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"},
    {XINPUT_GAMEPAD_LEFT_THUMB, "L3"},
    {XINPUT_GAMEPAD_RIGHT_THUMB, "R3"}
};

// === Estrutura de sequência ===
struct ButtonSequence {
    std::vector<std::string> steps;
    std::string action;
    std::string command; // comando a ser enviado pro ESP
};

// === Sequências configuráveis ===
std::vector<ButtonSequence> sequences = {
    {
        {"DPAD_RIGHT","DPAD_UP","A","A","B","DPAD_DOWN","DPAD_UP","A","DPAD_DOWN","DPAD_UP","A"},
        "Comando especial 1 detectado!",
        "especial1"
    },
    {
        {"A","B","A","B","Y"},
        "Código Konami Lite!",
        "konami_lite"
    },
    {
        {"DPAD_UP","DPAD_UP","DPAD_DOWN","DPAD_DOWN","B","A"},
        "Konami Code detectado!",
        "konami"
    }
};

// === Verifica se uma sequência está contida no histórico ===
bool matchSequence(const std::deque<std::string>& history, const std::vector<std::string>& seq) {
    if (history.size() < seq.size()) return false;
    auto it = history.end() - seq.size();
    for (size_t i = 0; i < seq.size(); ++i) {
        if (*(it + i) != seq[i]) return false;
    }
    return true;
}

// === Descoberta automática do ESP ===
std::pair<std::string,int> discoverESP(int discoveryPort = 30303, int timeoutMs = 1500, int tries = 3) {
    SOCKET udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (udp == INVALID_SOCKET) return {"",0};

    BOOL b = TRUE;
    setsockopt(udp, SOL_SOCKET, SO_BROADCAST, (const char*)&b, sizeof(b));

    sockaddr_in local;
    local.sin_family = AF_INET;
    local.sin_port = htons(0);
    local.sin_addr.s_addr = INADDR_ANY;
    bind(udp, (sockaddr*)&local, sizeof(local));

    sockaddr_in bc;
    bc.sin_family = AF_INET;
    bc.sin_port = htons(discoveryPort);
    bc.sin_addr.s_addr = INADDR_BROADCAST;

    const char* probe = "DISCOVER_ESP";

    fd_set readfds;
    timeval tv;

    for (int t = 0; t < tries; ++t) {
        sendto(udp, probe, (int)strlen(probe), 0, (sockaddr*)&bc, sizeof(bc));

        FD_ZERO(&readfds);
        FD_SET(udp, &readfds);
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;

        int sel = select(0, &readfds, nullptr, nullptr, &tv);
        if (sel > 0 && FD_ISSET(udp, &readfds)) {
            char buf[512];
            sockaddr_in from;
            int fromlen = sizeof(from);
            int len = recvfrom(udp, buf, sizeof(buf)-1, 0, (sockaddr*)&from, &fromlen);
            if (len > 0) {
                buf[len] = 0;
                std::string resp = buf;
                std::string fromIp = inet_ntoa(from.sin_addr);
                const std::string tag = "ESP_REPLY:";
                auto pos = resp.find(tag);
                if (pos != std::string::npos) {
                    int port = atoi(resp.substr(pos + tag.size()).c_str());
                    closesocket(udp);
                    return {fromIp, port};
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    closesocket(udp);
    return {"",0};
}

// === Principal ===
int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) {
        std::cerr << "WSAStartup falhou\n";
        return 1;
    }

    std::cout << "Procurando ESP na rede (UDP broadcast)...\n";
    auto found = discoverESP();
    if (found.first.empty()) {
        std::cerr << "Nenhum ESP encontrado.\n";
        WSACleanup();
        return 1;
    }

    std::string espIp = found.first;
    int espPort = found.second;
    std::cout << "ESP encontrado em " << espIp << ":" << espPort << "\n";

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        std::cerr << "Erro ao criar socket TCP\n";
        WSACleanup();
        return 1;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(espPort);
    inet_pton(AF_INET, espIp.c_str(), &serverAddr.sin_addr);

    if (connect(s, (sockaddr*)&serverAddr, sizeof(serverAddr)) != 0) {
        std::cerr << "Falha na conexão TCP\n";
        closesocket(s);
        WSACleanup();
        return 1;
    }

    std::cout << "Conectado ao ESP via TCP. Enviando eventos do controle...\n";

    XINPUT_STATE state;
    float last_lx = 0, last_ly = 0, last_rx = 0, last_ry = 0;
    float last_lt = 0, last_rt = 0;
    WORD last_buttons = 0;

    std::deque<std::string> buttonHistory;
    const size_t historyLimit = 30;

    while (true) {
        ZeroMemory(&state, sizeof(XINPUT_STATE));
        if (XInputGetState(0, &state) == ERROR_SUCCESS) {
            float lx = round1(state.Gamepad.sThumbLX / 32767.0f);
            float ly = round1(state.Gamepad.sThumbLY / 32767.0f);
            float rx = round1(state.Gamepad.sThumbRX / 32767.0f);
            float ry = round1(state.Gamepad.sThumbRY / 32767.0f);
            float lt = round1(state.Gamepad.bLeftTrigger / 255.0f);
            float rt = round1(state.Gamepad.bRightTrigger / 255.0f);
            WORD buttons = state.Gamepad.wButtons;

            bool any_change =
                changedf(lx, last_lx) ||
                changedf(ly, last_ly) ||
                changedf(rx, last_rx) ||
                changedf(ry, last_ry) ||
                changedf(lt, last_lt) ||
                changedf(rt, last_rt) ||
                (buttons != last_buttons);

            if (any_change) {
                std::ostringstream oss;
                oss << "{";
                bool first = true;

                auto add = [&](const std::string &key, float val) {
                    if (!first) oss << ",";
                    oss << "\"" << key << "\":" << std::fixed << std::setprecision(1) << val;
                    first = false;
                };

                if (changedf(lx, last_lx)) add("LX", lx);
                if (changedf(ly, last_ly)) add("LY", ly);
                if (changedf(rx, last_rx)) add("RX", rx);
                if (changedf(ry, last_ry)) add("RY", ry);
                if (changedf(lt, last_lt)) add("LT", lt);
                if (changedf(rt, last_rt)) add("RT", rt);

                for (auto &kv : buttonNames) {
                    WORD mask = kv.first;
                    bool was = (last_buttons & mask) != 0;
                    bool now = (buttons & mask) != 0;
                    if (was != now) {
                        if (!first) oss << ",";
                        oss << "\"" << kv.second << "\":" << (now ? "true" : "false");
                        first = false;

                        if (now) {
                            buttonHistory.push_back(kv.second);
                            if (buttonHistory.size() > historyLimit)
                                buttonHistory.pop_front();

                            for (const auto& seq : sequences) {
                                if (matchSequence(buttonHistory, seq.steps)) {
                                    std::cout << "\n>>> " << seq.action << " <<<\n\n";

                                    // envia para o ESP
                                    std::string espCmd = "{\"comando\":\"" + seq.command + "\"}\n";
                                    send(s, espCmd.c_str(), (int)espCmd.size(), 0);
                                }
                            }
                        }
                    }
                }

                oss << "}\n";
                std::string msg = oss.str();

                send(s, msg.c_str(), (int)msg.size(), 0);
                std::cout << msg;

                last_lx = lx; last_ly = ly;
                last_rx = rx; last_ry = ry;
                last_lt = lt; last_rt = rt;
                last_buttons = buttons;
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    closesocket(s);
    WSACleanup();
    return 0;
}
