#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "M1Arena.generated.h"

struct FM1Fighter
{
    USkeletalMeshComponent* Body = nullptr;
    FVector P = FVector::ZeroVector, Facing = FVector::ForwardVector;
    float HP = 100, Windup = 0, Recovery = 0, Flash = 0, LastDamage = 0;
    int32 Clip = -1;
    FVector Impact = FVector::ZeroVector;
};

UCLASS()
class AM1Arena : public AGameModeBase
{
    GENERATED_BODY()
public:
    AM1Arena();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
    friend class AM1Overlay;
    UPROPERTY() TArray<TObjectPtr<class UAnimSequence>> Clips;
    UPROPERTY() TObjectPtr<class ACameraActor> Camera;
    UPROPERTY() TObjectPtr<APlayerController> PC;
    FM1Fighter Hero;
    TArray<FM1Fighter> Mobs;
    FVector Goal, DashDir, Origin;
    int32 Target = -1, Hover = -1, Wave = 0, Kills = 0;
    int32 Resource=0;
    float Shortage=0, EvadeBuffer=0, LastPunch=0;
    int32 Combo=0;
    float Pulse = 0, Dodge = 0, Dash = 0, Swing = 0, Break = 0, Elapsed = 0;
    bool Recording = false, GroundDrag = false, Demo = false, Shot = false, LongTest = false;
    float TestClock = 0;
    int32 Restarts = 0;
    enum class ECue : uint8 { Strike, Dash, Hurt, Death, Nova, Count };
    UPROPERTY() TArray<TObjectPtr<class USoundBase>> Sounds;
    float NextCue[static_cast<int>(ECue::Count)] = {};
    void PlayCue(ECue Cue, float Volume, float Interval = .08f);
    UPROPERTY() TArray<TObjectPtr<class UPointLightComponent>> Fires;
    void Dress(USkeletalMeshComponent* Body,bool Player);
    float Zoom=1;
    bool Help=false;
    int32 HelpTestFrames=0;
    void BuildRoom();
    void StartWave();
    void Animate(FM1Fighter& F, int32 Index, float Rate = 1);
    void Controls(float Dt);
    void Damage(FM1Fighter& F, float Amount);
};

UCLASS()
class AM1Overlay : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    UPROPERTY() TObjectPtr<class UTexture2D> Raven;
    UPROPERTY() TObjectPtr<class UTexture2D> ResourceGlass;
    UPROPERTY() TObjectPtr<class UTexture2D> ClassMarks;
};
