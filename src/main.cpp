/*
author          Oliver Blaser
date            06.11.2026
copyright       GPL-3.0 - Copyright (c) 2026 Oliver Blaser
*/

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>

#include "common/ansi-esc.h"
#include "common/string.h"
#include "common/windows.h"
#include "common/winsock.h"
#include "gateway.h"
#include "project.h"
#include "server.h"
#include "util/macros.h"
#include "util/time.h"

#include <signal.h>


#define LOG_MODULE_LEVEL LOG_LEVEL_DBG
#define LOG_MODULE_NAME  MAIN
#include "common/log.h"



using std::cout;
using std::endl;
using std::setw;



enum ERRORCODE
{
    EC_OK = 0,
    EC_ERROR = 1,

    EC__begin_ = 79,

    EC_SERVER = EC__begin_,
    EC_GATEWAY,
    EC_WINSOCK,

    EC__end_,
    EC__max_ = 113,
};
static_assert(EC__end_ <= EC__max_, "too many error codes defined");



namespace argstr {
static const char* const noColour = "--no-colour";
static const char* const help = "--help";
static const char* const version = "--version";

static bool contains(int argc, char** argv, const std::string& arg);
}



static const std::string usageString = std::string(prj::binName) + " [PORT [SPCFG DEV BAUD [CONFIG]]]";



static volatile sig_atomic_t terminateSignal;



static int parseGatewayArgs(int argc, char** argv, gateway::Config& cfg);
static void printHelp();
static void printUsageAndTryHelp();
static void printVersion();

#ifdef _WIN32
static void handleSigintWin(int sig);
#else
static void signalHandlerXnix(int sig);
#endif



int main(int argc, char** argv)
{
    int err;

#if PRJ_DEBUG && 01
#define ___argsOverride (1)

    const bool dbgNoArgs = (argc <= 1);

    const char* dbgArgs[] = {
        argv[0],

        //"--help",
        //"--version",

        "1234",
        //"0",

        //"A,LF",
        //"A,LF,24",
        "A,CRLF,24",
        //"A,0103",

        //"COM7",
        "/dev/ttyUSB0",

        "9600",
        //"115200",

        // "7E2",

        //"--no-colour",

        NULL,
    };

    if (dbgNoArgs)
    {
        argc = (sizeof(dbgArgs) / sizeof(dbgArgs[0])) - 1; // don't count the NULL terminator element
        argv = (char**)dbgArgs;
    }

#endif // PRJ_DEBUG

    if (argstr::contains(argc, argv, argstr::noColour)) { ansi::initEscapeCodes(false); }
    else
    {
        ansi::initEscapeCodes(true);
#ifdef _WIN32
        windows::enableVTProcessing();
#endif
    }

#if ___argsOverride
    if (dbgNoArgs)
    {
        std::string argsStr;
        for (int i = 1; i < argc; ++i)
        {
            if (i > 1) { argsStr += (char)0x20; }
            argsStr += *(argv + i);
        }
        LOG_WRN("no args, DEBUG build is now using: %s%s", ansi::esc[SGR_FG_BMAGENTA], argsStr.c_str());
    }
#endif

    if (argstr::contains(argc, argv, argstr::help))
    {
        printHelp();
        return EC_OK;
    }

    if (argstr::contains(argc, argv, argstr::version))
    {
        printVersion();
        return EC_OK;
    }



    int port = 0;
    if (argc >= 2)
    {
        const char* const portStr = argv[1];
        port = std::atoi(portStr);
        if (!comm::isUInteger(portStr) || (port < 0) || (port > UINT16_MAX))
        {
            LOG_ERR("invalid port: %s", portStr);
            printUsageAndTryHelp();
            return EC_ERROR;
        }
    }

    bool gwEnabled = false;
    gateway::Config gwConfig;
    if (argc > 2)
    {
        err = parseGatewayArgs(argc, argv, gwConfig);
        if (err) { return EC_ERROR; }
        else { gwEnabled = true; }
    }



#ifdef _WIN32
    err = winsock::init();
    if (err) { return EC_WINSOCK; }
#endif

    terminateSignal = 0;
#ifdef _WIN32
    signal(SIGINT, handleSigintWin);
#else
    {
        struct sigaction sa;

        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = signalHandlerXnix;

        err = sigaction(SIGINT, &sa, NULL);
        if (err) { LOG_ERR_ERRNO("failed to set handler for SIGINT", errno); }

        err = sigaction(SIGTERM, &sa, NULL);
        if (err) { LOG_ERR_ERRNO("failed to set handler for SIGTERM", errno); }
    }
#endif

    server::Server srv((uint16_t)port, argc, argv);

    gateway::Client gwc(&srv, gwConfig);
    if (gwEnabled)
    {
        srv.registerClient(&gwc);
        std::thread thGateway(gateway::Client::task, &gwc);
        thGateway.detach();
    }

    std::thread thServer(server::Server::task, &srv);

    while (srv.sd.status() != thread::Status::killed)
    {
        if (terminateSignal)
        {
            LOG_INF("received SIGTERM/SIGINT");
            terminateSignal = 0;
            srv.sd.terminate(); // the server also terminates the gateway client
        }

        UTIL_sleep_ms(10);
    }

    thServer.join();

#ifdef _WIN32
    err = winsock::cleanup();
    if (err) { return EC_WINSOCK; }
#endif



    if (srv.sd.error()) { return EC_SERVER; }
    if (gwc.sd.error()) { return EC_GATEWAY; }

    return EC_OK;
}



int parseGatewayArgs(int argc, char** argv, gateway::Config& cfg)
{
    int err;
    gateway::ProtocolConfig protoCfg;

    if (argc < 5)
    {
        LOG_ERR("missing gateway arguments");
        printUsageAndTryHelp();
        return -(__LINE__);
    }

    const char* const spcfgStr = argv[2];
    const char* const portStr = argv[3];
    const char* const baudStr = argv[4];
    const char* cfgStr = "8N1";
    if (argc > 5) { cfgStr = argv[5]; }

    err = protoCfg.parse(spcfgStr);
    if (err)
    {
        LOG_ERR("invalid protocol config: %s", spcfgStr);
        return -(__LINE__);
    }

    const long long baud = std::atoll(baudStr);
    if ((baud < 1) || (baud > UINT32_MAX))
    {
        LOG_ERR("invalid baud rate: %s", baudStr);
        return -(__LINE__);
    }

    cfg.setProtocolConfig(protoCfg);
    cfg.setPort(portStr);
    cfg.setBaud((uint32_t)baud);

    err = cfg.parseConfig(cfgStr);
    if (err)
    {
        LOG_ERR("invalid serial port config: %s", cfgStr);
        return -(__LINE__);
    }

    return 0;
}

void printHelp()
{
    constexpr int lw = 20;

    cout << prj::appName << endl;
    cout << endl;
    cout << "Usage:" << endl;
    cout << "  " << usageString << endl;
    cout << endl;
    cout << "PORT:   TCP port to listen for clients (0 for default)" << endl;
    cout << "SPCFG:  serial protocol config" << endl;
    cout << "DEV:    serial port, e.g.: \"/dev/ttyS4\", \"COM3\"" << endl;
    cout << "BAUD:   baudrate of the serial port" << endl;
    cout << "CONFIG: serial config, default: 8N1" << endl;
    cout << endl;
    cout << "Options:" << endl;
    cout << std::left << setw(lw) << std::string("  ") + argstr::noColour << "monochrome console output" << endl;
    cout << std::left << setw(lw) << std::string("  ") + argstr::help << "prints this help text" << endl;
    cout << std::left << setw(lw) << std::string("  ") + argstr::version << "prints version info" << endl;
    cout << endl;
    cout << endl;
    cout << "Serial Protocol Config:" << endl;
    cout << endl;
    cout << "  ASCII Protocol: \"A,STOP[,START]\"" << endl;
    cout << "    Start and stop symbols can be a hexadecimal number or an identifier: \"LF\"," << endl;
    cout << "    \"CR\", \"CRLF\", \"NULL\"" << endl;
    cout << endl;
    cout << "  Binary Protocol: \"B,TO[,LEN]\"" << endl;
    cout << "    TO:  timout as microseconds" << endl;
    cout << "    LEN: byte offset of the length specifier of the message" << endl;
    cout << endl;
    cout << endl;
    cout << "Website: <" << prj::website << ">" << endl;
}

void printUsageAndTryHelp()
{
    cout << "Usage: " << usageString << "\n\n";
    cout << "Try '" << prj::binName << " --help' for more options." << endl;
}

void printVersion()
{
    const int ATTR_UNUSED maj = PRJ_VERSION_MAJ;
    const int ATTR_UNUSED min = PRJ_VERSION_MIN;
    const int ATTR_UNUSED pat = PRJ_VERSION_PAT;
    const char* const pr = PRJ_VERSION_PRSTR;
    const char* const build = PRJ_VERSION_BUILD;

    const int hasPr = (pr[0] != 0);
    const int ATTR_UNUSED hasBuild = (build[0] != 0);

    cout << prj::appName << "   ";
    if (hasPr) { cout << ansi::esc[SGR_FG_BMAGENTA]; }
    cout << PRJ_VERSION_STR;
    if (hasPr) { cout << ansi::esc[SGR_FG_DEFAULT]; }
#if PRJ_DEBUG
    cout << "   " << ansi::esc[SGR_FG_BRED] << "DEBUG" << ansi::esc[SGR_FG_DEFAULT] << "   " << __DATE__ << " " << __TIME__;
#endif
    cout << endl;

    cout << endl;
    cout << "project page: " << prj::website << endl;
    cout << endl;
    cout << "Copyright (c) " << prj::copyrightYear << " Oliver Blaser." << endl;
    cout << "License: GNU GPLv3 <http://gnu.org/licenses/>." << endl;
    cout << "This is free software. There is NO WARRANTY." << endl;
}

#ifdef _WIN32
void handleSigintWin(int sig)
{
    LOG_DBG("%s", __func__);

    terminateSignal = 1;

    // don't reassign, so the second CTRL+C is handled in the system default manner
    // signal(SIGINT, handleSigintWin);
}
#else
void signalHandlerXnix(int sig)
{
    // no logging, printf, malloc, mutexes, ...

    if ((sig == SIGINT) || (sig == SIGTERM)) { terminateSignal = 1; }
}
#endif

bool argstr::contains(int argc, char** argv, const std::string& arg)
{
    for (int i = 1; i < argc; ++i)
    {
        if (*(argv + i) == arg) { return true; }
    }

    return false;
}



#ifdef PRJ_VERSION_STR
#include <stdio.h>
#include <string.h>
const char* PRJ___versionStr___()
{
    static char tmp[30] = "X.Y.Z-pr+build";

    if (tmp[0] == 'X')
    {
        int printRes;

        const int maj = PRJ_VERSION_MAJ;
        const int min = PRJ_VERSION_MIN;
        const int pat = PRJ_VERSION_PAT;
        const char* const pr = PRJ_VERSION_PRSTR;
        const char* const build = PRJ_VERSION_BUILD;

        const int hasPr = (pr[0] != 0);
        const int hasBuild = (build[0] != 0);

        if (hasPr && !hasBuild) { printRes = snprintf(tmp, sizeof(tmp), "%i.%i.%i-%s", maj, min, pat, pr); }
        else if (!hasPr && hasBuild) { printRes = snprintf(tmp, sizeof(tmp), "%i.%i.%i+%s", maj, min, pat, build); }
        else if (hasPr && hasBuild) { printRes = snprintf(tmp, sizeof(tmp), "%i.%i.%i-%s+%s", maj, min, pat, pr, build); }
        else { printRes = snprintf(tmp, sizeof(tmp), "%i.%i.%i", maj, min, pat); }

        if (!((printRes > 0) && (printRes < (int)sizeof(tmp))))
        {
#ifdef _MSC_VER
#pragma warning(suppress :4996)
            strncpy(tmp, "X.Y.Z-pr+build", sizeof(tmp));
#else
            strncpy(tmp, "X.Y.Z-pr+build", sizeof(tmp));
#endif
            tmp[sizeof(tmp) - 1] = 0;
        }
    }

    return tmp;
}
#endif // PRJ_VERSION_STR



#define COMMON_LOG_DEFINE_FUNCTIONS
#include "common/log.h"
