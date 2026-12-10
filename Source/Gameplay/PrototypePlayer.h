#pragma once
namespace Lost {
class Player {
public:
    void SetCrouching(bool crouching) { crouching_=crouching; }
    bool IsCrouching() const { return crouching_; }
    float X() const { return x_; }
    float Z() const { return z_; }
    float EyeHeight() const { return crouching_ ? 0.85f : 1.6f; }
    float CurrentEyeHeight() const { return currentEyeHeight_; }
    float Radius() const { return crouching_ ? 0.30f : 0.35f; }
    float Stamina() const { return stamina_; }
    float Yaw() const { return yaw_; }
    float Pitch() const { return pitch_; }
    void Look(float deltaX,float deltaY);
    void SetPosition(float x,float z) { x_=x;z_=z; }
    void Move(float horizontal,float forward,float deltaSeconds,bool sprinting);
private:
    float x_=0.0f;
    float z_=0.0f;
    bool crouching_=false;
    float yaw_=3.14159265f;
    float pitch_=0.0f;
    float currentEyeHeight_=1.6f;
    float stamina_=1.0f;
};
}
