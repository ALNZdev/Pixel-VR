#include "controllers.h"
#include "driverlog.h"
#include "vrmath.h"
#include <mutex>
#include <cmath>
#include <algorithm>
#include <cctype>
#include "pipe_handler.h"
#include "main.h"

namespace
{
    std::string NormalizeRenderModelName(std::string name)
    {
        name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) {
            return std::isspace(c) || c == '-' || c == '_';
        }), name.end());
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return name;
    }

    std::string GetControllerRenderModelPath(const std::string& configuredName, bool leftHand)
    {
        const std::string name = NormalizeRenderModelName(configuredName);
        const char* side = leftHand ? "left" : "right";
        std::string relativePath;

        if (name == "vive" || name == "vivewand" || name == "vivewand1.5" || name == "htcvive")
            return "{pixelvr}/rendermodels/Vive Wand 1.5";
        if (name == "playstationvr2sense" || name == "psvr2" || name == "psvr2sense") relativePath = std::string("Playstation VR2 Sense/playstation_vr2_sense_") + side;
        else if (name == "steamframe" || name == "frame") relativePath = std::string("Steam/Steam Frame/frame_controller_") + side;
        else if (name == "oculuscv1" || name == "cv1") relativePath = std::string("Oculus/Oculus CV1/oculus_cv1_controller_") + side;
        else if (name == "oculusrifts" || name == "rifts") relativePath = std::string("Oculus/Oculus Rift S/oculus_rifts_controller_") + side;
        else if (name == "oculusquest" || name == "quest") relativePath = std::string("Oculus/Oculus Quest/oculus_quest_controller_") + side;
        else if (name == "oculusquest2" || name == "quest2") relativePath = std::string("Oculus/Oculus Quest 2/oculus_quest2_controller_") + side;
        else if (name == "oculusquestpro" || name == "questpro") relativePath = std::string("Oculus/Oculus Quest Pro/oculus_quest_pro_controller_") + side;
        else if (name == "oculusquestplus" || name == "questplus" || name.empty()) relativePath = std::string("Oculus/Oculus Quest Plus/oculus_quest_plus_controller_") + side;
        else if (name == "pico4s") relativePath = std::string("Pico/Pico 4S/pico_4s_") + side + "controller";
        else if (name == "piconeo2") relativePath = std::string("Pico/Pico Neo 2/pico_neo2_") + side + "controller";
        else if (name == "piconeo3") relativePath = std::string("Pico/Pico Neo 3/pico_neo3_") + side + "controller";
        else if (name == "picophoenix" || name == "picophoeinx") relativePath = std::string("Pico/Pico Phoeinx/pico_phoeinx_") + side + "controller";
        else if (name == "valveindex" || name == "index") relativePath = std::string("Steam/Valve Index Knu Ev 2.0/valve_controller_knu_ev2_0_") + side;
        else if (name == "valveindex1.0" || name == "index1.0") relativePath = std::string("Steam/Valve Index Knu 1.0/valve_controller_knu_1_0_") + side;
        else if (name == "valveindex1.3" || name == "index1.3") relativePath = std::string("Steam/Valve Index Knu Ev 1.3/valve_controller_knu_ev1_3_") + side;
		else if (name == "playstationmove" || name == "psmove") return "{pixelvr}/rendermodels/psmove_controller";
        else relativePath = std::string("Oculus/Oculus Quest Plus/oculus_quest_plus_controller_") + side;
        return std::string("{pixelvr}/rendermodels/") + relativePath;
    }

    vr::DriverPose_t MakePositionAndPipeRotationPose(
        float x,
        float y,
        float z,
        float qw,
        float qx,
        float qy,
        float qz,
        bool tracked,
        double angularVelocityX = 0.0,
        double angularVelocityY = 0.0,
        double angularVelocityZ = 0.0,
        double poseTimeOffset = 0.0)
    {
        vr::DriverPose_t pose{};

        pose.deviceIsConnected = true;
        pose.poseIsValid = tracked;
        pose.result = tracked
            ? vr::TrackingResult_Running_OK
            : vr::TrackingResult_Running_OutOfRange;

        pose.vecPosition[0] = x;
        pose.vecPosition[1] = y;
        pose.vecPosition[2] = z;

        pose.qRotation = { qw, qx, qy, qz };
        pose.qWorldFromDriverRotation = { 1.0f, 0.0f, 0.0f, 0.0f };
        pose.qDriverFromHeadRotation = { 1.0f, 0.0f, 0.0f, 0.0f };

        pose.vecVelocity[0] = 0.0f;
        pose.vecVelocity[1] = 0.0f;
        pose.vecVelocity[2] = 0.0f;

        pose.vecAngularVelocity[0] = angularVelocityX;
        pose.vecAngularVelocity[1] = angularVelocityY;
        pose.vecAngularVelocity[2] = angularVelocityZ;

        pose.poseTimeOffset = poseTimeOffset;

        return pose;
    }

    void NormalizeQuaternion(float& qw, float& qx, float& qy, float& qz)
    {
        const float length = std::sqrt(qw * qw + qx * qx + qy * qy + qz * qz);

        if (length <= 0.000001f)
        {
            qw = 1.0f;
            qx = 0.0f;
            qy = 0.0f;
            qz = 0.0f;
            return;
        }

        qw /= length;
        qx /= length;
        qy /= length;
        qz /= length;
    }

    void RotateVectorByQuaternion(float qw, float qx, float qy, float qz,
        double& x, double& y, double& z)
    {
        const double tx = 2.0 * (qy * z - qz * y);
        const double ty = 2.0 * (qz * x - qx * z);
        const double tz = 2.0 * (qx * y - qy * x);
        x += qw * tx + (qy * tz - qz * ty);
        y += qw * ty + (qz * tx - qx * tz);
        z += qw * tz + (qx * ty - qy * tx);
    }
}

MyControllerDeviceDriver::MyControllerDeviceDriver(vr::ETrackedControllerRole role)
    : m_unObjectId(vr::k_unTrackedDeviceIndexInvalid), m_ulPropertyContainer(vr::k_ulInvalidPropertyContainer),
    m_eRole(role), m_bActive(false)
{
    m_inputHandles.fill(0);
    m_sSerialNumber = (role == vr::TrackedControllerRole_LeftHand) ? "Left" : "Right";
    m_sModelNumber = "PixelVR Controllers";
}

void MyControllerDeviceDriver::LoadSettings()
{
    // El intervalo de chequeo es global (se guarda una sola vez en la
    // sección "driver_pixelvr" del .vrsettings), lo comparten HMD y controles.
    m_settingsCheckIntervalMs = vr::VRSettings()->GetInt32("driver_pixelvr", "settingsCheckInterval");
    if (m_settingsCheckIntervalMs <= 0) m_settingsCheckIntervalMs = 500;

    m_bEnablePSMTracking = vr::VRSettings()->GetBool("driver_pixelvr", "enablePSMTracking");

    char renderModel[128] = {};
    vr::VRSettings()->GetString("driver_pixelvr", "controllerRenderModel", renderModel, sizeof(renderModel));
    m_sRenderModel = GetControllerRenderModelPath(renderModel, m_eRole == vr::TrackedControllerRole_LeftHand);

    const std::string section = (m_eRole == vr::TrackedControllerRole_LeftHand)
        ? "driver_pixelvr_left_controller"
        : "driver_pixelvr_right_controller";

    m_fHapticAmplitude = vr::VRSettings()->GetFloat(section.c_str(), "hapticAmplitude");
    if (m_fHapticAmplitude <= 0.0f) m_fHapticAmplitude = 1.0f;

    m_bEnableHaptics = vr::VRSettings()->GetBool(section.c_str(), "enableHaptics");
    if (!m_bEnableHaptics) {
        m_fHapticAmplitude = 0.0f;
    }
}

vr::EVRInitError MyControllerDeviceDriver::Activate(uint32_t unObjectId) {
    m_unObjectId = unObjectId;
    m_ulPropertyContainer = vr::VRProperties()->TrackedDeviceToPropertyContainer(m_unObjectId);

    LoadSettings();

    vr::VRProperties()->SetUint64Property(
        m_ulPropertyContainer,
        vr::Prop_CurrentUniverseId_Uint64,
        kPixelVrTrackingUniverseId);

    vr::VRProperties()->SetStringProperty(m_ulPropertyContainer, vr::Prop_ModelNumber_String, m_sModelNumber.c_str());
    vr::VRProperties()->SetInt32Property(m_ulPropertyContainer, vr::Prop_ControllerRoleHint_Int32, m_eRole);

    vr::VRProperties()->SetStringProperty(m_ulPropertyContainer, vr::Prop_RenderModelName_String, m_sRenderModel.c_str());

    const char* controllerType = (m_eRole == vr::TrackedControllerRole_LeftHand)
        ? "pixelvr_left" : "pixelvr_right";
    vr::VRProperties()->SetStringProperty(m_ulPropertyContainer, vr::Prop_ControllerType_String, controllerType);

    const char* profilePath = (m_eRole == vr::TrackedControllerRole_LeftHand)
        ? "{pixelvr}/input/left/pixelvr_controller_left.json"
        : "{pixelvr}/input/right/pixelvr_controller_right.json";
    vr::VRProperties()->SetStringProperty(m_ulPropertyContainer, vr::Prop_InputProfilePath_String, profilePath);

    vr::VRProperties()->SetInt32Property(m_ulPropertyContainer,
        vr::Prop_DeviceClass_Int32,
        vr::TrackedDeviceClass_Controller);

    vr::VRProperties()->SetBoolProperty(m_ulPropertyContainer,
        vr::Prop_WillDriftInYaw_Bool, false);

    vr::VRProperties()->SetBoolProperty(m_ulPropertyContainer,
        vr::Prop_DeviceIsWireless_Bool, true);

    vr::VRProperties()->SetBoolProperty(m_ulPropertyContainer,
        vr::Prop_DeviceProvidesBatteryStatus_Bool, false);

    vr::VRProperties()->SetStringProperty(m_ulPropertyContainer,
        vr::Prop_ManufacturerName_String,
        "PixelVR Project");

    vr::VRProperties()->SetInt32Property(m_ulPropertyContainer,
        vr::Prop_ControllerHandSelectionPriority_Int32,
        (m_eRole == vr::TrackedControllerRole_LeftHand) ? 1 : 0);

    if (m_eRole == vr::TrackedControllerRole_LeftHand)
    {
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/x/click", &m_inputHandles[MyComponent_x_click]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/x/touch", &m_inputHandles[MyComponent_x_touch]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/y/click", &m_inputHandles[MyComponent_y_click]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/y/touch", &m_inputHandles[MyComponent_y_touch]);

        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/trigger/click", &m_inputHandles[MyComponent_trigger_click_left]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/trigger/touch", &m_inputHandles[MyComponent_trigger_touch_left]);
        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/trigger/value", &m_inputHandles[MyComponent_trigger_value_left], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/grip/click", &m_inputHandles[MyComponent_grip_click_left]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/grip/touch", &m_inputHandles[MyComponent_grip_touch_left]);
        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/grip/value", &m_inputHandles[MyComponent_grip_value_left], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);

        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/system/click", &m_inputHandles[MyComponent_system_click_left]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/menu/click", &m_inputHandles[MyComponent_menu_click_left]);

        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/joystick/x", &m_inputHandles[MyComponent_thumbstick_x_left], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/joystick/y", &m_inputHandles[MyComponent_thumbstick_y_left], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/joystick/click", &m_inputHandles[MyComponent_thumbstick_click_left]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/joystick/touch", &m_inputHandles[MyComponent_thumbstick_touch_left]);
    }
    else if (m_eRole == vr::TrackedControllerRole_RightHand)
    {
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/a/click", &m_inputHandles[MyComponent_a_click]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/a/touch", &m_inputHandles[MyComponent_a_touch]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/b/click", &m_inputHandles[MyComponent_b_click]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/b/touch", &m_inputHandles[MyComponent_b_touch]);

        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/trigger/click", &m_inputHandles[MyComponent_trigger_click_right]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/trigger/touch", &m_inputHandles[MyComponent_trigger_touch_right]);
        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/trigger/value", &m_inputHandles[MyComponent_trigger_value_right], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);

        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/grip/click", &m_inputHandles[MyComponent_grip_click_right]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/grip/touch", &m_inputHandles[MyComponent_grip_touch_right]);
        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/grip/value", &m_inputHandles[MyComponent_grip_value_right], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);

        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/system/click", &m_inputHandles[MyComponent_system_click_right]);

        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/joystick/x", &m_inputHandles[MyComponent_thumbstick_x_right], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
        vr::VRDriverInput()->CreateScalarComponent(m_ulPropertyContainer, "/input/joystick/y", &m_inputHandles[MyComponent_thumbstick_y_right], vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/joystick/click", &m_inputHandles[MyComponent_thumbstick_click_right]);
        vr::VRDriverInput()->CreateBooleanComponent(m_ulPropertyContainer, "/input/joystick/touch", &m_inputHandles[MyComponent_thumbstick_touch_right]);
    }

    m_bActive = true;
    return vr::VRInitError_None;
}

vr::DriverPose_t MyControllerDeviceDriver::GetPose()
{
    // Posición: por defecto viene de PSMoveServiceEx. Si el usuario apaga
    // PSM tracking (enablePSMTracking=false), usamos la posición que ya
    // viaja en el paquete del pipe (lPos/rPos) en su lugar.
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    bool posTracked = false;
    AllData remote{};
    std::chrono::steady_clock::time_point receiptTime{};
    {
        std::lock_guard<std::mutex> lock(g_DataMutex);
        remote = g_RemoteData;
        receiptTime = g_RemoteDataReceiptTime;
    }

    if (!m_bEnablePSMTracking)
    {
        if (m_eRole == vr::TrackedControllerRole_LeftHand)
        {
            posX = remote.lPosX;
            posY = remote.lPosY;
            posZ = remote.lPosZ;
            posTracked = remote.left_status;
        }
        else
        {
            posX = remote.rPosX;
            posY = remote.rPosY;
            posZ = remote.rPosZ;
            posTracked = remote.right_status;
        }
    }
    else
    {
        PSMTrackingManager::TrackingData tracking{};

        if (!g_psmTracking.GetTrackingData(tracking))
        {
            return MakePositionAndPipeRotationPose(
                0.0f, 0.0f, 0.0f,
                1.0f, 0.0f, 0.0f, 0.0f,
                false
            );
        }

        posTracked = (m_eRole == vr::TrackedControllerRole_LeftHand) ? tracking.leftTracked : tracking.rightTracked;
        posX = (m_eRole == vr::TrackedControllerRole_LeftHand) ? tracking.leftPosX : tracking.rightPosX;
        posY = (m_eRole == vr::TrackedControllerRole_LeftHand) ? tracking.leftPosY : tracking.rightPosY;
        posZ = (m_eRole == vr::TrackedControllerRole_LeftHand) ? tracking.leftPosZ : tracking.rightPosZ;
    }

    float qw = 1.0f;
    float qx = 0.0f;
    float qy = 0.0f;
    float qz = 0.0f;

    double angularVelocityX, angularVelocityY, angularVelocityZ;
    if (m_eRole == vr::TrackedControllerRole_LeftHand)
    {
        qw = remote.left_qw; qx = remote.left_qx;
        qy = remote.left_qy; qz = remote.left_qz;
        angularVelocityX = remote.leftAngularVelocityX;
        angularVelocityY = remote.leftAngularVelocityY;
        angularVelocityZ = remote.leftAngularVelocityZ;
    }
    else
    {
        qw = remote.right_qw; qx = remote.right_qx;
        qy = remote.right_qy; qz = remote.right_qz;
        angularVelocityX = remote.rightAngularVelocityX;
        angularVelocityY = remote.rightAngularVelocityY;
        angularVelocityZ = remote.rightAngularVelocityZ;
    }

    NormalizeQuaternion(qw, qx, qy, qz);
    RotateVectorByQuaternion(qw, qx, qy, qz,
        angularVelocityX, angularVelocityY, angularVelocityZ);

    double age = 0.0;
    if (receiptTime != std::chrono::steady_clock::time_point{})
    {
        age = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - receiptTime).count();
        if (!std::isfinite(age) || age < 0.0) age = 0.0;
        if (age > 0.1) age = 0.1;
    }

    return MakePositionAndPipeRotationPose(
        posX, posY, posZ,
        qw, qx, qy, qz,
        posTracked,
        angularVelocityX, angularVelocityY, angularVelocityZ,
        -age
    );
}

void MyControllerDeviceDriver::MyRunFrame() {
    if (m_unObjectId == vr::k_unTrackedDeviceIndexInvalid) return;

    // ─── Hot-reload de default.vrsettings (ver hmd.cpp para más detalle) ──
    const auto now = std::chrono::steady_clock::now();
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastSettingsCheck).count();

    if (elapsedMs >= m_settingsCheckIntervalMs)
    {
        LoadSettings();
        m_lastSettingsCheck = now;
    }

    vr::DriverPose_t pose = GetPose();
    vr::VRServerDriverHost()->TrackedDevicePoseUpdated(m_unObjectId, pose, sizeof(vr::DriverPose_t));

    std::lock_guard<std::mutex> lock(g_DataMutex);
    if (m_eRole == vr::TrackedControllerRole_LeftHand) {
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_x_click], g_RemoteData.left_a, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_x_touch], g_RemoteData.left_a, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_y_click], g_RemoteData.left_b, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_y_touch], g_RemoteData.left_b, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_trigger_click_left], g_RemoteData.left_trigger, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_trigger_touch_left], g_RemoteData.left_trigger, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_trigger_value_left], g_RemoteData.left_trigger ? 1.0f : 0.0f, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_grip_click_left], g_RemoteData.left_grip, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_grip_touch_left], g_RemoteData.left_grip, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_grip_value_left], g_RemoteData.left_grip ? 1.0f : 0.0f, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_system_click_left], g_RemoteData.left_system, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_menu_click_left], g_RemoteData.left_system, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_thumbstick_x_left], g_RemoteData.left_stick_x, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_thumbstick_y_left], g_RemoteData.left_stick_y, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_thumbstick_click_left], g_RemoteData.left_stick_click, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_thumbstick_touch_left], g_RemoteData.left_stick_click || std::abs(g_RemoteData.left_stick_x) > 0.1f || std::abs(g_RemoteData.left_stick_y) > 0.1f, 0);
    }
    else if (m_eRole == vr::TrackedControllerRole_RightHand)
    {
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_a_click], g_RemoteData.right_a, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_a_touch], g_RemoteData.right_a, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_b_click], g_RemoteData.right_b, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_b_touch], g_RemoteData.right_b, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_trigger_click_right], g_RemoteData.right_trigger, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_trigger_touch_right], g_RemoteData.right_trigger, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_trigger_value_right], g_RemoteData.right_trigger ? 1.0f : 0.0f, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_grip_click_right], g_RemoteData.right_grip, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_grip_touch_right], g_RemoteData.right_grip, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_grip_value_right], g_RemoteData.right_grip ? 1.0f : 0.0f, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_system_click_right], g_RemoteData.right_system, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_thumbstick_x_right], g_RemoteData.right_stick_x, 0);
        vr::VRDriverInput()->UpdateScalarComponent(m_inputHandles[MyComponent_thumbstick_y_right], g_RemoteData.right_stick_y, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_thumbstick_click_right], g_RemoteData.right_stick_click, 0);
        vr::VRDriverInput()->UpdateBooleanComponent(m_inputHandles[MyComponent_thumbstick_touch_right], g_RemoteData.right_stick_click || std::abs(g_RemoteData.right_stick_x) > 0.1f || std::abs(g_RemoteData.right_stick_y) > 0.1f, 0);
    }
}

void MyControllerDeviceDriver::Deactivate() { m_bActive = false; }
void MyControllerDeviceDriver::EnterStandby() {}
void* MyControllerDeviceDriver::GetComponent(const char* pchComponentNameAndVersion) { return nullptr; }
void MyControllerDeviceDriver::DebugRequest(const char* pchRequest, char* pchResponseBuffer, uint32_t unResponseBufferSize) {}
