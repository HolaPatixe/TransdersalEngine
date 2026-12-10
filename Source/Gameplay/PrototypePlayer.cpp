#include "PrototypePlayer.h"
#include <algorithm>
#include <cmath>
namespace Lost {
void Player::Move(float horizontal,float forward,float dt,bool sprinting) {
    const float targetEye=EyeHeight();
    currentEyeHeight_+=(targetEye-currentEyeHeight_)*(std::min)(1.0f,dt*8.0f);
    const float length=std::sqrt(horizontal*horizontal+forward*forward);
    const bool running=sprinting&&!crouching_&&length>0.0001f&&stamina_>0.05f;
    stamina_=(std::max)(0.0f,(std::min)(1.0f,stamina_+(running?-dt*0.35f:dt*0.22f)));
    if(length<=0.0f)return;
    const float baseSpeed=2.7f*(crouching_?0.5f:1.0f)*(running?1.85f:1.0f);
    const float speed=baseSpeed*dt/length;
    const float sinYaw=std::sin(yaw_),cosYaw=std::cos(yaw_);
    x_+=(horizontal*cosYaw+forward*sinYaw)*speed;
    z_+=(-horizontal*sinYaw+forward*cosYaw)*speed;
}
void Player::Look(float deltaX,float deltaY) {
    constexpr float sensitivity=0.0025f;
    yaw_+=deltaX*sensitivity;
    pitch_=(std::max)(-1.45f,(std::min)(1.45f,pitch_-deltaY*sensitivity));
}
}
