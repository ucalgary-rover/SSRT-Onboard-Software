#ifndef IMU_H
#define IMU_H
#include <cstddef>
#if defined(_WIN32) || defined(_WIN64)
// for serial ports above "COM9", we must use this extended syntax of "\\.\COMx".
// also works for COM0 to COM9.
// https://docs.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilea?redirectedfrom=MSDN#communications-resources
#define SERIAL_PORT "\\\\.\\COM3"
#endif
#if defined(__linux__) || defined(__APPLE__)
#define SERIAL_PORT \
    "/dev/serial/by-id/usb-STMicroelectronics_STM32_Virtual_ComPort_206D32785242-if00"
#endif
#include "EasyObjectDictionary.h"
#include "EasyProfile.h"
#include "sensors/sensor_base.hpp"
#include "serialib.h"
// TransducerM communication library instantiation:

#define BAUD_RATE 115200
#define F_C 0

class IMUSensor : public SensorBase {
    struct IMUData {
        float roll;
        float pitch;
        float yaw;
        float heading_deg;
        float speedX;
        float speedY;
    };

private:
    EasyObjectDictionary eOD;
    EasyProfile eP;

    float random_value(float max, float min);
    
protected:
    void sensor_loop() override;

public:
    explicit IMUSensor(const std::string& topic,
                       std::chrono::milliseconds update_interval = std::chrono::milliseconds(500));
    // single read/generate methods that can be called individually as needed
    // void read_RPY(float* array,
    //               byte* buffer);  // array is a 3 long array, 0 is roll 1 is pitch 2 is yaw.
    //                               // buffer is a large char* that will be written over
    // void read_MAG(float* array,
    //               byte* buffer);  // *array is a 3 long array, 0 is roll 1 is pitch 2
    //                               // is yaw, port is which port the IMU is connected to

    void generate_data(IMUData& data);

    // methods to be used inside of the read functions

    void RPY_MAG_requests(IMUData& data, serialib& serial);

    void RPY_request(IMUData& data, serialib& serial);

    void MAG_request(IMUData& data, serialib& serial);

    int parse_data(double* data, char* rxData, int rxSize, EP_CMD_TYPE_ wanted);
    
    void read_data(serialib& serial, IMUData& data, double* acc, double* vel);

    std::chrono::time_point<std::chrono::steady_clock> ACC_filtered(serialib& serial, double* data); //fills an array with x,y,z acceleration, removes gravity
    
    void xyzPosition(serialib& serial, double* acc, IMUData& vel); 

    void print_distance_travelled(int acc);
    
    void request_pattern(serialib& serial, EP_CMD_TYPE_ request_type, double* data);
};

#endif
