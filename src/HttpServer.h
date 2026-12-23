#ifndef _HTTP_SERVER_H_
#define _HTTP_SERVER_H_

#include "WebServerBase.h"

class GreeAc;

class HttpServer: public WebServerBase {
    public:
        HttpServer(Logger* logger, NetworkSettings* networkSettings, const GreeAc& ac);
        void registerHandlers();
        void handle_root();
        void handle_get();
        void handle_on();
        void handle_off();
        void handle_settings();
        void handle_blink();

    private:
        const GreeAc& ac;
};

#endif
