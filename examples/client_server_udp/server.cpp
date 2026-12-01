// Это реализация сервера. Для него необходимо:
// - создать файловый дескриптор сокета
// - закрепить сетевой адрес за сокетом
// - начать прослушивание сокета
// - принять соединение
// - читать/писать данные по сокету принятного соединения

#include <network_common.hpp>

#include <iostream>
#include <cstring>

int main()
{
    Startup();

    // Создаем файловый дескриптор сокета:
    // - AF_INET означает "Address Family - internet IPv4"
    // - SOCK_DGRAM - это сокет датаграмм, для взаимодействия по сети будет использоваться
    //                 протокол транспортного уровня UDP (контроль передачи не выполняется)
    // - 0 - протокол выбирается автоматически, однако можно указать что-либо конкретное
    socket_t sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock == -1)
    {
        std::cerr << "Error creating socket: " << std::strerror( errno ) << std::endl;
        return 1;
    }

    // Задаем адрес сервера, по которому будет закреплен сокет
    // По хорошему, этот адрес должен быть не петлей, но для теста сойдет
    short port = 12345;

    // Этими действиями мы преобразуем адрес к нужному внутреннему представлению
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    // Обратите внимание на функцию htons - она расшифровывается как
    // Host TO Network Short - перевести порядок следования байт в числе типа short из хостового в сетевой
    // Сетевой порядок следования байт - это Big Endian, а на хосте с архитектурой x86 - Little Endian.
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;

    // Закрепляем сокет сервера за переданным адресом
    int rv = bind(sock, reinterpret_cast< sockaddr* >( &addr ), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error binding socket: " << std::strerror( errno ) << std::endl;
        close(sock); // При любой ошибке и дальше нужно сначала закрыть сокет, а потом выйти
        return 1;
    }

    std::cout << "Started listening connections on 0.0.0.0:" << port << std::endl;

    sockaddr_in clientAddr{};
    socklen_t clientAddrLen = 0;
    char data[64];
    while (true)
    {
        // Принимаем данные с клиента с помощью recv
        // В Unix для тех же целей можно использовать read()
        ssize_t bytes = recvfrom(sock, data, static_cast<netsize_t>(sizeof(data)), 0, reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen);
        if (bytes <= 0)
        {
            break;
        }

        std::cout.write(data, bytes);
        std::cout << std::endl;
    }

    // Закрываем сокет, вместе с ним соединение
    close(sock);

    Cleanup();
    return 0;
}