#include "sensors/imu.hpp"
#include "runtime_flags.hpp"

#include <cmath>
#include <filesystem>  // needed for runtime_error
IMUSensor::IMUSensor(const std::string& topic, std::chrono::milliseconds update_interval)
    : SensorBase(topic, update_interval), eOD(EasyObjectDictionary()), eP(&eOD) {}

float IMUSensor::random_value(float max, float min) {
    return (std::rand() / (float)RAND_MAX) * (max - min) + min;
}

static auto previous = std::chrono::steady_clock::now();



void IMUSensor::generate_data(IMUData& data) {
    static bool initialized = false;

    if (!initialized) {
        data.roll = random_value(180.0f, -180.0f);
        data.yaw = random_value(180.0f, -180.0f);
        data.pitch = random_value(180.0f, -180.0f);
        data.heading_deg = 0;
        data.speedX = 0;
        data.speedY = 0;

        initialized = true;
    } else {
        data.roll += random_value(5.0f, -5.0f);
        if (data.roll > 360) {  // Roll back if we exceed 360
            data.roll -= 360;
        } else if (data.roll < 0) {  // Roll forward if we go below 0
            data.roll += 360;
        }
        data.pitch += random_value(5.0f, -5.0f);
        if (data.pitch > 180) {
            data.pitch -= 360;
        } else if (data.pitch < -180) {
            data.pitch += 360;
        }
        data.yaw += random_value(5.0f, -5.0f);
        if (data.yaw > 180) {
            data.yaw -= 360;
        } else if (data.yaw < -180) {
            data.yaw += 360;
        }
        data.heading_deg += random_value(5.0f, -5.0f);
        if (data.heading_deg > 180) {
            data.heading_deg -= 360;
        } else if (data.heading_deg < -180) {
            data.heading_deg += 360;
        }
    }
}

// Returns true if a packet with the wanted command was parsed into data.
// Drains every complete packet found in the buffer and the library queue.
// returns 1 on an RPY type
// returns 2 on an ACC type
int IMUSensor::parse_data(double* data, char* rxData, int rxSize, EP_CMD_TYPE_ wanted) {
    bool foundWanted = false;
    Ep_Header header;

    // First call pushes the new bytes in. Later calls pass size 0 to pull out
    // any further complete packets already sitting in the queue.
    char* src = rxData;
    int size = rxSize;

    while (EP_SUCC_ == eP.On_RecvPkg(src, size, &header)) {
        src = rxData;
        size = 0;

        switch (header.cmd) {
            case EP_CMD_RPY_: {
                Ep_RPY rpy; 
                if (EP_SUCC_ == eOD.Read_Ep_RPY(&rpy)) {
                    data[0] = rpy.roll;
                    data[1] = rpy.pitch;
                    data[2] = rpy.yaw;
                    if (wanted == EP_CMD_RPY_) foundWanted = true;
                }
                return header.cmd;
            }
            case EP_CMD_Raw_GYRO_ACC_MAG_: {
                Ep_Raw_GyroAccMag raw;
                if (EP_SUCC_ == eOD.Read_Ep_Raw_GyroAccMag(&raw)) {
                    const float G = 9.80665f;  // sensor reports acc in g
                    data[0] = raw.acc[0] * G;
                    data[1] = raw.acc[1] * G;
                    data[2] = raw.acc[2] * G;
                    if (wanted == EP_CMD_Raw_GYRO_ACC_MAG_) foundWanted = true;
                }
                return header.cmd;
            }
            case EP_CMD_GRAVITY_:{
                 Ep_Gravity gv;
                if (EP_SUCC_ == eOD.Read_Ep_Gravity(&gv)) {
                    const float G = 9.80665f;  // same constant as the ACC case, sensor reports g
                    data[0] = gv.g[0] * G;
                    data[1] = gv.g[1] * G;
                    data[2] = gv.g[2] * G;
                    if (wanted == EP_CMD_GRAVITY_) foundWanted = true;
                }
                return header.cmd;
            }
            default:
                // Streamed or unrelated packet, ignore it.
                break;
        }
    }
    if(!foundWanted){
        std::cout << "IMU did not find what was looking for\n" << "IMU was looking for: "<< wanted << std::endl<< "and found: " << header.cmd <<"\n";
    }
    return 0;
}

void IMUSensor::request_pattern(serialib& serial, EP_CMD_TYPE_ type, double* data){
    serial.flushReceiver();  // drop stale or streamed bytes, remove if your serialib lacks it
    uint16 toId = EP_ID_BROADCAST_;  //       You can also choose to boardcast the request without
                                        //       specifying the target device ID



        if (EP_SUCC_ ==
            eOD.Write_Ep_Request(
                toId,
                type)) {  // Step 2: Write the device ID into the data structure
                                            // (i.e. the request itself) pending to be sent
            EP_ID_TYPE_ txToId;
            char* txPkgData;
            int txPkgSize;
            EP_CMD_TYPE_ txCmd = EP_CMD_REQUEST_;  // Step 3: Define what type of data we are
                                                            // requesting for. (in this example, we are
                                                            // requesting EP_CMD_Raw_GYRO_ACC_MAG_ readings.
            if (EP_SUCC_ == eP.On_SendPkg(txCmd, &txToId, &txPkgData,
                                        &txPkgSize)) {  // Step 4: create a package out of the data
                                                        // structure (i.e. the payload) to be sent
                serial.writeBytes(txPkgData, txPkgSize);  // Step 5:  Send the package via Serial Port
            }else{
                std::cout << "unable to build request packet " << (int)type << "\n";
                return;
            }
        } else{
            std::cout << "unable to write request " << (int)type << "\n";
            return;
        }
    char buffer[255] = {};
    int expected = (type == EP_CMD_Raw_GYRO_ACC_MAG_) ? 49 : 25;
    int n = serial.readBytes(buffer, expected, 40);
    int found  = parse_data(data,buffer,n,type);
     if(found != type){ 
        std::cout<<"wrong data type" << (int)type <<std::endl;
        std::cout <<"found " << found << std::endl; 
        return;
    }
   
}

void IMUSensor::RPY_MAG_requests(IMUData& data, serialib& serial) {
    double rpy[3] = {0, 0, 0};
    request_pattern(serial, EP_CMD_RPY_, rpy);   // make request_pattern return bool
    data.roll = rpy[0];
    data.pitch = rpy[1];
    data.heading_deg = rpy[2];
}

// void IMUSensor::MAG_request(IMUData& data, serialib& serial) {
//     // this whole function might be trashed
//     //    uint16 toId = ui->spinBox_TX_Request_ShortId->value();     // Step 1: Get the destination
//     //    device ID to which the request is sent
//     uint16 toId = EP_ID_BROADCAST_;  //       You can also choose to boardcast the request without
//                                      //       specifying the target device ID
//     if (EP_SUCC_ ==
//         eOD.Write_Ep_Request(
//             toId,
//             EP_CMD_Raw_GYRO_ACC_MAG_)) {  // Step 2: Write the device ID into the data structure
//                                           // (i.e. the request itself) pending to be sent
//         EP_ID_TYPE_ txToId;
//         char* txPkgData;
//         int txPkgSize;
//         EP_CMD_TYPE_ txCmd = EP_CMD_REQUEST_;  // Step 3: Define what type of data we are
//                                                         // requesting for. (in this example, we are
//                                                         // requesting Roll-Pitch-Yaw readings.
//         if (EP_SUCC_ == eP.On_SendPkg(txCmd, &txToId, &txPkgData,
//                                       &txPkgSize)) {  // Step 4: create a package out of the data
//                                                       // structure (i.e. the payload) to be sent
//             serial.writeBytes(txPkgData, txPkgSize);  // Step 5:  Send the package via Serial Port
//         }
//     }
//     char buffer[255];
//     serial.readBytes(buffer, 255, 200);
//     double rpy[3] = {0,0,0};
//     if(parse_data(rpy, buffer, 255, true) != 1) std::cout << "wrong data type MAG\n"; return;

//     data.heading_deg = rpy[2];
// }

std::chrono::time_point<std::chrono::steady_clock> IMUSensor::ACC_filtered(serialib& serial, double* data){
    double acc[3] = {};
    double grav[3] = {};
    auto start = std::chrono::steady_clock::now();
    request_pattern(serial, EP_CMD_Raw_GYRO_ACC_MAG_, acc); 
    request_pattern(serial, EP_CMD_GRAVITY_, grav);
    acc[0] -= grav[0];
    acc[1] -= grav[1];
    acc[2] -= grav[2];
    double frequency_removed = 100; //hz
    auto end = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    double alpha = (2*3.14* frequency_removed * elapsed/1000000.0) / (2*3.14* frequency_removed * elapsed/1000000.0 + 1);
    data[0] = alpha * acc[0] + (1-alpha)*data[0];
    data[1] = alpha * acc[1] + (1-alpha)*data[1];
    // data[0] = acc[0];
    // data[1] = acc[1];
    // data[2] = acc[2];
    if (data[0]*data[0] <= 0.05*0.05) data[0] = 0;
    if (data[1]*data[1] <= 0.05*0.05) data[1] = 0;
    if (data[2]*data[2] <= 0.05*0.05) data[2] = 0;
    // std::cout << "data[0]: " <<data[0]<<std::endl;
    // std::cout << "data[1]: " <<data[1]<<std::endl;
    // std::cout << "data[2]: " <<data[2]<<std::endl;
    // std::cout << "dt" << elapsed<<std::endl;
    return start;
}
void IMUSensor::xyzPosition(serialib& serial, double* acc, IMUData& data){
    ACC_filtered(serial, acc);
    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - previous).count();
    double limit = 0.05*0.05; //always square the limit
    previous = now;
    if (dt > 0.5) return;   // first call or a stall

    static double bias[2] = {0, 0};
    static double quiet = 0;
    static double ax_prev = 0, ay_prev = 0;   // NEW: last sample, for trapezoidal integration

    // 1. Warmup: keep the sensor still for the first 10 s while the bias settles
    static const auto t0 = now;
    if (std::chrono::duration<double>(now - t0).count() < 10.0) {
        bias[0] = acc[0];
        bias[1] = acc[1];
        std::cout << "warming up\n";
        return;
    }

    double ax = acc[0] - bias[0];
    double ay = acc[1] - bias[1];

    // "still" means small acceleration held for 0.15 s, not a single sample
    bool small = ax*ax < limit && ay*ay < limit;
    quiet = small ? quiet + dt : 0;

    if (quiet > 0.15) {
        data.speedX = data.speedY = 0;
        bias[0] += 0.05 * (acc[0] - bias[0]);   // bias follows the resting reading
        bias[1] += 0.05 * (acc[1] - bias[1]);
        return;                                  // position frozen while still
    }

    // 2. Velocity leak: a leftover velocity error fades out instead of carrying on
    const double TAU = 4.0;                      // CHANGED: was 1.5 seconds
    double leak = std::exp(-dt / TAU);
    data.speedX = (data.speedX + 0.5*(ax + ax_prev)*dt) * leak;   // CHANGED: trapezoidal
    data.speedY = (data.speedY + 0.5*(ay + ay_prev)*dt) * leak;
    ax_prev = ax;                                // NEW
    ay_prev = ay;


    if(data.speedX*data.speedX > limit || data.speedY*data.speedY > limit){
        std::cout << "velocity change\nx: " << data.speedX <<"\ny: " << data.speedY<<std::endl;
    }

}

void IMUSensor::read_data(serialib& serial, IMUData& data, double* acc, double* vel) {
    IMUSensor::RPY_MAG_requests(data,serial);
    IMUSensor::xyzPosition(serial,acc, data);
    // std::cout << data.heading_deg << std::endl;
}

void IMUSensor::sensor_loop() {
    IMUData data = {};
    double acc[3] = {0,0,0};
    double vel[3] = {0,0,0};
    serialib serial;
    if(!g_debug_mode.load()) {
        char errorOpening = serial.openDevice(SERIAL_PORT, BAUD_RATE);
        // If connection fails, return the error code otherwise, display a success message
        if (errorOpening != 1) {
            std::cout << errorOpening;
        }
    }
    
    IMUSensor::generate_data(
        data);  // initialize with random data so we have something to publish before the first read

    while (m_running) {
        // get data

        if(g_debug_mode.load()) {
            // Simulated data.
            generate_data(data);  // add some random noise to the data so it changes over time
        } else {
            read_data(serial, data,acc,vel);
        } 

        // publish data
        if (m_callback) {
            m_callback(m_topic, &data, sizeof(data));
        }

        // wait for more data
        std::this_thread::sleep_for(m_update_interval);
    }
    if(!g_debug_mode.load()) {
        serial.closeDevice();
    }
    
}
