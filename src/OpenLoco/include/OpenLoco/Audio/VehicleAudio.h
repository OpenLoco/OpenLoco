#include "Types.hpp"

namespace OpenLoco::Audio
{
    void initialiseVehicleReverb();
    void tickVehicleNoise();
    void stopVehicleNoise();
    void stopVehicleNoise(EntityId head);
    void pauseVehicleNoise();
    void unpauseVehicleNoise();
}
