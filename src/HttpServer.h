#ifndef _HTTP_SERVER_H_
#define _HTTP_SERVER_H_

#include "WebServerBase.h"

class HttpServer: public WebServerBase {
    public:
        HttpServer(Logger* logger, NetworkSettings* networkSettings);
        void registerHandlers();
        void handle_root();
        void handle_get();
        void handle_set();
        void handle_help();
        void handle_on();
        void handle_off();
        void handle_settings();
        void handle_blink();
};

#endif
