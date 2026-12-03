#ifndef LOG_H
#define LOG_H
#define FF_LOG_DEBUG 0
#define FF_LOG_VERBOSE 1
#define FF_LOG_INFO 2
#define FF_LOG_IMPORTANT 3
#define FF_LOG_CRITICAl 4
#define FF_LOG_ERROR 5

inline static void FFLog(std::string message, unsigned int importance)
{
    FF::cout << message << std::endl;
}



#endif // LOG_H
