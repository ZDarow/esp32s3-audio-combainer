ESP-ROM:esp32s3-20210327
Build:Mar 27 2021
rst:0x1 (POWERON),boot:0x8 (SPI_FAST_FLASH_BOOT)
SPIWP:0xee
mode:DIO, clock div:1
load:0x3fce2820,len:0x149c
load:0x403c8700,len:0xccc
load:0x403cb700,len:0x2f40
entry 0x403c8918
I (24) boot: ESP-IDF 0fe9b702 2nd stage bootloader
I (25) boot: compile time Dec  3 2026 11:14:39
I (25) boot: chip revision: v0.2
I (25) boot.esp32s3: Boot SPI Speed : 80MHz
I (29) boot.esp32s3: SPI Mode       : DIO
I (32) boot.esp32s3: SPI Flash Size : 2MB
I (36) boot: Partition Table:
I (39) boot: ## Label            Usage          Type ST Offset   Length
I (45) boot:  0 nvs              WiFi data        01 02 00009000 00006000
I (52) boot:  1 phy_init         RF data          01 01 0000f000 00001000
I (58) boot:  2 factory          factory app      00 00 00010000 00100000
I (65) esp_image: segment 0: paddr=00010020 vaddr=3c0b0020 size=33dc0h (212416) map
I (110) esp_image: segment 1: paddr=00043de8 vaddr=3fc9b200 size=04edch ( 20188) load
I (115) esp_image: segment 2: paddr=00048ccc vaddr=40374000 size=0734ch ( 29516) load
I (122) esp_image: segment 3: paddr=00050020 vaddr=42000020 size=a4248h (672328) map
I (243) esp_image: segment 4: paddr=000f4270 vaddr=4037b34c size=0fde4h ( 64996) load
I (257) esp_image: segment 5: paddr=0010405c vaddr=50000000 size=00020h (    32) load
I (267) boot: Loaded app from partition at offset 0x10000
[0;32mI (272) cpu_start: Multicore app[0m
[0;32mI (281) cpu_start: GPIO 44 and 43 are used as console UART I/O pins[0m
[0;32mI (282) cpu_start: Pro cpu start user code[0m
[0;32mI (282) cpu_start: cpu freq: 160000000 Hz[0m
[0;32mI (286) app_init: Application information:[0m
[0;32mI (291) app_init: Project name:     audio_combainer[0m
[0;32mI (296) app_init: App version:      08bff11-dirty[0m
[0;32mI (302) app_init: Compile time:     Dec  3 2026 11:13:46[0m
[0;32mI (308) app_init: ELF file SHA256:  b27068dd7...[0m
[0;32mI (313) app_init: ESP-IDF:          0fe9b702[0m
[0;32mI (318) efuse_init: Min chip rev:     v0.0[0m
[0;32mI (323) efuse_init: Max chip rev:     v0.99 [0m
[0;32mI (328) efuse_init: Chip rev:         v0.2[0m
[0;32mI (332) heap_init: Initializing. RAM available for dynamic allocation:[0m
[0;32mI (340) heap_init: At 3FCA4580 len 00045190 (276 KiB): RAM[0m
[0;32mI (346) heap_init: At 3FCE9710 len 00005724 (21 KiB): RAM[0m
[0;32mI (352) heap_init: At 3FCF0000 len 00008000 (32 KiB): DRAM[0m
[0;32mI (358) heap_init: At 600FE000 len 00001FE8 (7 KiB): RTCRAM[0m
[0;32mI (366) spi_flash: detected chip: generic[0m
[0;32mI (369) spi_flash: flash io: dio[0m
[0;33mW (373) spi_flash: Detected size(16384k) larger than the size in the binary image header(2048k). Using the size in the binary image header.[0m
[0;32mI (386) sleep_gpio: Configure to isolate all GPIO pins in sleep state[0m
[0;32mI (393) sleep_gpio: Enable automatic switching of GPIO sleep configuration[0m
[0;32mI (401) main_task: Started on CPU0[0m
[0;32mI (411) main_task: Calling app_main()[0m
[0;32mI (411) audio_player: Аудиокомбайн на ESP32-S3 — P2: Аудиопайплайн + Wi-Fi[0m
[0;32mI (421) audio_player: GPIO: WS=4, BCLK=5, DOUT=6, MCLK=NC[0m
[0;32mI (421) audio_player: Инициализация Wi-Fi STA...[0m
[0;32mI (451) pp: pp rom version: e7ae62f[0m
[0;32mI (451) net80211: net80211 rom version: e7ae62f[0m
I (461) wifi:wifi driver task: 3fca94e8, prio:23, stack:6656, core=0
I (471) wifi:wifi firmware version: 249f088
I (471) wifi:wifi certification version: v7.0
I (471) wifi:config NVS flash: enabled
I (471) wifi:config nano formatting: disabled
I (471) wifi:Init data frame dynamic rx buffer num: 32
I (481) wifi:Init static rx mgmt buffer num: 5
I (481) wifi:Init management short buffer num: 32
I (491) wifi:Init dynamic tx buffer num: 32
I (491) wifi:Init static tx FG buffer num: 2
I (491) wifi:Init static rx buffer size: 1600
I (501) wifi:Init static rx buffer num: 10
I (501) wifi:Init dynamic rx buffer num: 32
[0;32mI (511) wifi_init: rx ba win: 6[0m
[0;32mI (511) wifi_init: accept mbox: 6[0m
[0;32mI (511) wifi_init: tcpip mbox: 32[0m
[0;32mI (521) wifi_init: udp mbox: 6[0m
[0;32mI (521) wifi_init: tcp mbox: 6[0m
[0;32mI (531) wifi_init: tcp tx win: 5760[0m
[0;32mI (531) wifi_init: tcp rx win: 5760[0m
[0;32mI (531) wifi_init: tcp mss: 1440[0m
[0;32mI (541) wifi_init: WiFi IRAM OP enabled[0m
[0;32mI (541) wifi_init: WiFi RX IRAM OP enabled[0m
[0;32mI (551) phy_init: phy_version 712,87e8c20e,Apr 13 2026,18:51:10[0m
I (591) wifi:mode : sta (68:ee:8f:4d:47:b4)
I (591) wifi:enable tsf
[0;32mI (591) wifi_sta: Wi-Fi STA инициализирован[0m
[0;32mI (591) wifi_sta: Wi-Fi STA запущен, подключение...[0m
[0;32mI (601) audio_player: Подключение к сети Keenetic...[0m
E (611) wifi:sta is connecting, cannot set config
I (611) wifi:new:<11,2>, old:<1,0>, ap:<255,255>, sta:<11,2>, prof:1, snd_ch_cfg:0x0
I (621) wifi:state: init -> auth (0xb0)
[0;31mE (631) wifi_sta: Не удалось установить конфигурацию Wi-Fi: ESP_ERR_WIFI_STATE[0m
[0;31mE (661) audio_player: Не удалось запустить подключение к Wi-Fi: ESP_ERR_WIFI_STATE[0m
[0;31mE (701) audio_player: Wi-Fi подключение не удалось, продолжаем без сети[0m
[0;32mI (1011) audio_pipeline: Декодер инициализирован: формат=1, 44100 Гц, 2 каналов, 16 бит[0m
I (1011) wifi:state: auth -> init (0x600)
D (1021) i2s_common: tx channel is registered on I2S0 successfully[0m
D (1021) i2s_common: DMA malloc info: dma_desc_num = 6, dma_desc_buf_size = dma_frame_num * slot_num * data_bit_width = 960[0m
D (1031) i2s_std: Clock division info: [sclk] 160000000 Hz [mdiv] 14 76/441 [mclk] 11289600 Hz [bdiv] 8 [bclk] 1411200 Hz[0m
I (1031) wifi:new:<11,0>, old:<11,2>, ap:<255,255>, sta:<11,2>, prof:1, snd_ch_cfg:0x0
D (1051) i2s_std: The tx channel on I2S0 has been initialized to STD mode successfully[0m
[0;33mW (1051) wifi_sta: Wi-Fi отключён от точки доступа[0m
[0;32mI (1071) wifi_sta: Попытка повторного подключения 1/5[0m
D (1081) i2s_common: i2s tx channel enabled[0m
[0;32mI (1081) audio_pipeline: HTTP stream задача запущена[0m
[0;32mI (1091) audio_pipeline: Декодер задача запущена, размер кадра=256 байт[0m
[0;32mI (1101) audio_player: Событие: состояние изменено на 1[0m
[0;32mI (1111) audio_pipeline: Состояние: 0 → 1[0m
[0;32mI (1111) audio_pipeline: Аудиопайплайн создан[0m
[0;32mI (1121) audio_player: Аудиопайплайн создан, начинаем воспроизведение...[0m
[0;32mI (1131) audio_player: Состояние=1, громкость=80%, позиция=0 мс, Wi-Fi=отключён[0m
[0;32mI (1191) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (1191) audio_pipeline: Состояние: 1 → 4[0m
[0;31mE (1191) esp-tls: couldn't get hostname for :icecast.radiofrance.fr: getaddrinfo() returns 202, addrinfo=0x0[0m
[0;31mE (1201) transport_base: Failed to open a new connection: 32769[0m
[0;31mE (1201) HTTP_CLIENT: Connection failed, sock < 0[0m
[0;31mE (1211) audio_pipeline: Не удалось подключиться к HTTP потоку: ESP_ERR_HTTP_CONNECT[0m
[0;32mI (1221) audio_player: Событие: состояние изменено на 5[0m
[0;32mI (1231) audio_pipeline: Состояние: 4 → 5[0m
[0;32mI (1231) audio_player: Событие: переподключение к потоку[0m
[0;32mI (1241) audio_pipeline: Переподключение попытка 1/5 через 3000 мс[0m
[0;33mW (2201) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (3211) audio_player: Событие: опустошение буфера (underrun)[0m
I (3401) wifi:new:<11,2>, old:<11,0>, ap:<255,255>, sta:<11,2>, prof:1, snd_ch_cfg:0x0
I (3401) wifi:state: init -> auth (0xb0)
[0;32mI (4251) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (4251) audio_pipeline: Состояние: 5 → 4[0m
[0;31mE (4251) esp-tls: couldn't get hostname for :icecast.radiofrance.fr: getaddrinfo() returns 202, addrinfo=0x0[0m
[0;33mW (4261) audio_player: Событие: опустошение буфера (underrun)[0m
[0;31mE (4261) transport_base: Failed to open a new connection: 32769[0m
I (4281) wifi:[0;31mE (4281) HTTP_CLIENT: Connection failed, sock < 0[0m
state: auth -> assoc (0x0)
[0;31mE (4291) audio_pipeline: Не удалось подключиться к HTTP потоку: ESP_ERR_HTTP_CONNECT[0m
I (4291) wifi:[0;32mI (4301) audio_player: Событие: состояние изменено на 5[0m
state: assoc -> run (0x10)[0;32mI (4311) audio_pipeline: Состояние: 4 → 5[0m

[0;32mI (4321) audio_player: Событие: переподключение к потоку[0m
[0;32mI (4321) audio_pipeline: Переподключение попытка 2/5 через 3000 мс[0m
I (4411) wifi:connected with Keenetic, aid = 3, channel 11, 40D, bssid = 50:ff:20:9b:04:ad
I (4421) wifi:security: WPA3-SAE H2E, phy: bgn, rssi: -38, cipher(pairwise:CCMP, group:CCMP), pmf:1
I (4431) wifi:pm start, type: 1

I (4431) wifi:dp: 1, bi: 102400, li: 3, scale listen interval from 307200 us to 307200 us
I (4431) wifi:set rx beacon pti, rx_bcn_pti: 0, bcn_timeout: 25000, mt_pti: 0, mt_time: 10000
[0;32mI (4441) wifi_sta: Wi-Fi подключён к точке доступа[0m
I (4451) wifi:AP's beacon interval = 102400 us, DTIM period = 1
I (4461) wifi:<ba-add>idx:0 (ifx:0, 50:ff:20:9b:04:ad), tid:0, ssn:3, winSize:64
[0;33mW (5281) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (5771) esp_netif_handlers: sta ip: 192.168.1.133, mask: 255.255.255.0, gw: 192.168.1.1[0m
[0;32mI (5771) wifi_sta: Получен IP-адрес: 192.168.1.133[0m
[0;32mI (6141) audio_player: Состояние=5, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (6291) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (7301) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (7331) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (7331) audio_pipeline: Состояние: 5 → 4[0m
[0;32mI (7631) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (7641) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (7641) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (7651) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (7661) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (7661) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (7671) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (7681) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (7681) audio_player: Событие: переподключение к потоку[0m
[0;33mW (8311) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (9321) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (10331) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (10691) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (10811) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (10811) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (10821) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (10821) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (10831) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (10841) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (10851) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (10851) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (10861) audio_player: Событие: переподключение к потоку[0m
[0;32mI (11141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (11341) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (12351) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (13361) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (13871) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (14091) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (14091) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (14101) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (14101) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (14111) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (14121) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (14121) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (14131) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (14141) audio_player: Событие: переподключение к потоку[0m
[0;33mW (14371) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (15381) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (16141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (16391) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (17141) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (17261) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (17261) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (17271) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (17281) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (17281) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (17291) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (17301) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (17301) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (17311) audio_player: Событие: переподключение к потоку[0m
[0;33mW (17401) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (18411) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (19421) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (20321) audio_pipeline: Состояние: 4 → 4[0m
[0;33mW (20431) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (20431) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (20441) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (20451) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (20451) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (20461) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (20471) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (20471) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (20481) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (20481) audio_player: Событие: переподключение к потоку[0m
[0;32mI (21141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (21441) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (22451) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (23461) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (23491) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (23611) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (23611) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (23621) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (23621) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (23631) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (23641) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (23651) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (23651) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (23661) audio_player: Событие: переподключение к потоку[0m
[0;33mW (24471) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (25481) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (26141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (26491) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (26671) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (26781) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (26781) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (26791) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (26801) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (26801) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (26811) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (26821) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (26821) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (26831) audio_player: Событие: переподключение к потоку[0m
[0;33mW (27501) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (28511) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (29521) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (29841) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (29961) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (29961) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (29971) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (29981) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (29981) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (29991) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (30001) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (30001) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (30011) audio_player: Событие: переподключение к потоку[0m
[0;33mW (30531) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (31141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (31541) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (32551) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (33021) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (33141) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (33151) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (33151) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (33161) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (33171) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (33171) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (33181) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (33191) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (33191) audio_player: Событие: переподключение к потоку[0m
[0;33mW (33561) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (34571) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (35581) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (36141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;32mI (36201) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (36331) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (36331) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (36341) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (36351) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (36351) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (36361) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (36371) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (36371) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (36381) audio_player: Событие: переподключение к потоку[0m
[0;33mW (36591) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (37601) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (38611) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (39391) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (39581) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (39591) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (39591) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (39601) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (39611) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (39611) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;33mW (39621) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (39621) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (39641) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (39641) audio_player: Событие: переподключение к потоку[0m
[0;33mW (40641) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (41141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (41651) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (42651) audio_pipeline: Состояние: 4 → 4[0m
[0;33mW (42661) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (43211) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (43221) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (43221) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (43231) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (43241) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (43241) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (43251) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (43261) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (43261) audio_player: Событие: переподключение к потоку[0m
[0;33mW (43671) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (44681) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (45691) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (46141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;32mI (46271) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (46441) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (46451) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (46461) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (46461) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (46471) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (46481) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (46481) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (46491) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (46491) audio_player: Событие: переподключение к потоку[0m
[0;33mW (46701) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (47711) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (48721) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (49501) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (49621) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (49621) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (49631) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (49631) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (49641) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (49651) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (49661) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (49661) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (49671) audio_player: Событие: переподключение к потоку[0m
[0;33mW (49731) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (50741) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (51141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (51751) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (52681) audio_pipeline: Состояние: 4 → 4[0m
[0;33mW (52761) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (52791) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (52791) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (52801) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (52811) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (52811) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (52821) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (52831) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (52831) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (52841) audio_player: Событие: переподключение к потоку[0m
[0;33mW (53771) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (54781) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (55791) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (55851) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (55971) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (55971) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (55981) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (55981) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (55991) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (56001) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (56001) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (56011) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (56021) audio_player: Событие: переподключение к потоку[0m
[0;32mI (56141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (56801) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (57811) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (58821) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (59021) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (59141) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (59141) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (59151) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (59161) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (59161) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (59171) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (59181) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (59191) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (59191) audio_player: Событие: переподключение к потоку[0m
[0;33mW (59831) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (60841) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (61141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (61851) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (62201) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (62321) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (62321) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (62331) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (62341) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (62341) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (62351) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (62361) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (62361) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (62371) audio_player: Событие: переподключение к потоку[0m
[0;33mW (62861) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (63871) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (64881) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (65381) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (65511) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (65511) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (65521) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (65521) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (65531) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (65541) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (65541) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (65551) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (65561) audio_player: Событие: переподключение к потоку[0m
[0;33mW (65891) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (66141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (66901) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (67911) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (68561) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (68721) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (68721) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (68731) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (68741) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (68741) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (68751) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (68761) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (68761) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (68771) audio_player: Событие: переподключение к потоку[0m
[0;33mW (68921) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (69931) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (70941) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (71141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;32mI (71781) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (71941) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (71941) audio_player: Событие: состояние изменено на 2[0m
[0;33mW (71951) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (71951) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (71971) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (71971) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (71981) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (71991) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (71991) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (72001) audio_player: Событие: переподключение к потоку[0m
[0;33mW (72971) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (73981) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (74991) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (75011) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (75161) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (75171) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (75171) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (75181) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (75191) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (75191) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (75201) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (75211) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (75211) audio_player: Событие: переподключение к потоку[0m
[0;33mW (76001) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (76141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (77011) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (78021) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (78221) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (78391) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (78391) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (78401) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (78411) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (78411) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (78421) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (78431) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (78441) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (78441) audio_player: Событие: переподключение к потоку[0m
[0;33mW (79031) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (80041) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (81051) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (81141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;32mI (81451) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (81571) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (81571) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (81581) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (81581) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (81591) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (81601) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (81601) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (81611) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (81621) audio_player: Событие: переподключение к потоку[0m
[0;33mW (82061) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (83071) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (84081) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (84621) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (84751) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (84761) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (84761) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (84771) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (84771) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (84781) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (84791) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (84801) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (84801) audio_player: Событие: переподключение к потоку[0m
[0;33mW (85091) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (86101) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (86141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;33mW (87111) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (87811) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (87921) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (87921) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (87931) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (87931) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (87941) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (87951) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (87951) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (87961) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (87961) audio_player: Событие: переподключение к потоку[0m
[0;33mW (88121) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (89131) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (90141) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (90971) audio_pipeline: Состояние: 4 → 4[0m
[0;32mI (91091) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (91091) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (91101) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (91111) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (91111) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (91121) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (91131) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (91141) audio_player: Состояние=4, громкость=80%, позиция=0 мс, Wi-Fi=подключён[0m
[0;32mI (91141) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (91151) audio_player: Событие: переподключение к потоку[0m
[0;33mW (91151) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (92181) audio_player: Событие: опустошение буфера (underrun)[0m
[0;33mW (93191) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (94161) audio_pipeline: Состояние: 4 → 4[0m
[0;33mW (94201) audio_player: Событие: опустошение буфера (underrun)[0m
[0;32mI (94231) audio_pipeline: HTTP stream подключён: URL=http://icecast.radiofrance.fr/fip-midfi.mp3, статус=0, длина=0[0m
[0;32mI (94231) audio_player: Событие: состояние изменено на 2[0m
[0;32mI (94241) audio_pipeline: Состояние: 4 → 2[0m
[0;32mI (94251) audio_pipeline: Состояние: 2 → 2[0m
[0;33mW (94251) audio_pipeline: HTTP поток закончен или ошибка: ret=0[0m
[0;32mI (94261) audio_pipeline: HTTP_EVENT_DISCONNECTED[0m
[0;32mI (94271) audio_player: Событие: состояние изменено на 4[0m
[0;32mI (94271) audio_pipeline: Состояние: 2 → 4[0m
[0;32mI (94281) audio_player: Событие: переподключение к потоку[0m
