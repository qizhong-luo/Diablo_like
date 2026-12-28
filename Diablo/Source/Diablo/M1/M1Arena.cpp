#include "M1Arena.h"
#include "M1ClassStyle.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "Sound/SoundBase.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"

namespace
{
    constexpr float Radius = 330, PulseCD = 3.2f, DodgeCD = 1.6f;
    // Build one class-coloured glass surface. Only the liquid level changes per frame.
    UTexture2D* MakeGlass(FLinearColor Tint)
    {
        constexpr int32 Side=256;
        UTexture2D* Tex=UTexture2D::CreateTransient(Side,Side,PF_B8G8R8A8);
        auto& Bulk=Tex->GetPlatformData()->Mips[0].BulkData;
        FColor* Data=static_cast<FColor*>(Bulk.Lock(LOCK_READ_WRITE));
        for(int Y=0;Y<Side;Y++)
        for(int X=0;X<Side;X++)
        {
            float U=(X+.5f)/128-1,V=(Y+.5f)/128-1;
            float R=FMath::Sqrt(U*U+V*V);
            float Warp=FMath::PerlinNoise2D({U*3,V*3});
            float Vein=FMath::Abs(FMath::PerlinNoise2D({U*8+Warp*3,V*8+Warp*2}));
            float Fire=.58f+.37f*V+.27f*Warp+.36f*FMath::Exp(-Vein*16);
            float Rim=FMath::Exp(-FMath::Square((R-.88f)*24));
            float Glint=FMath::Exp(-FMath::Square((U+V+1.08f)*12)-FMath::Square((U-V-.14f)*3));
            FLinearColor C=Tint*(Fire*FMath::Clamp((1-R)*4,.15f,1.f)+.32f*Rim);
            C+=FLinearColor::White*(.85f*Glint+.09f*Rim);
            C.A=FMath::Clamp((1-R)*128,0.f,1.f);
            Data[Y*Side+X]=C.ToFColor(true);
        }
        Bulk.Unlock();
        Tex->SRGB=true;
        Tex->UpdateResource();
        return Tex;
    }
    // Pillar footprint plus fighter clearance, in cm.
    const FVector Pillars[]={{310,475,0},{310,-475,0},{-310,475,0},{-310,-475,0}};
    constexpr double Clearance=108;
    FVector Inside(FVector V)
    {
        V=FVector(FMath::Clamp(V.X,-690.,690.),FMath::Clamp(V.Y,-980.,980.),0);
        for(const auto& P:Pillars)
        {
            FVector D=V-P;
            if(D.Size()<Clearance)
                return P+(D.IsNearlyZero()?FVector::ForwardVector:D.GetSafeNormal())*Clearance;
        }
        return V;
    }
    bool ClearPath(FVector A,FVector B)
    {
        for(const auto& P:Pillars)
            if(FMath::PointDistToSegment(P,A,B)<Clearance-.001) return false;
        return true;
    }
    FVector Slide(FVector A,FVector Delta)
    {
        // Substeps also cover knockback and dash at low frame rates.
        int Steps=FMath::Max(1,FMath::CeilToInt(Delta.Size()/8.));
        for(int i=0;i<Steps;i++) A=Inside(A+Delta/Steps);
        return A;
    }

    struct FRoomRoutes
    {
        static constexpr int N=32;
        FVector Nodes[N];
        double Cost[N][N];
        FRoomRoutes()
        {
            for(int i=0;i<N;i++)
                Nodes[i]=Pillars[i/8]+FRotator(0,45*(i%8),0).Vector()*120;
            for(int i=0;i<N;i++)
                for(int j=0;j<N;j++)
                    Cost[i][j]=ClearPath(Nodes[i],Nodes[j])?FVector::Dist(Nodes[i],Nodes[j]):1.e9;
            for(int k=0;k<N;k++)
                for(int i=0;i<N;i++)
                    for(int j=0;j<N;j++)
                        Cost[i][j]=FMath::Min(Cost[i][j],Cost[i][k]+Cost[k][j]);
        }
        FVector Next(FVector A,FVector B) const
        {
            if(ClearPath(A,B)) return B;
            double Tail[N],Best=1.e9;
            FVector Result=A;
            for(int j=0;j<N;j++)
                Tail[j]=ClearPath(Nodes[j],B)?FVector::Dist(Nodes[j],B):1.e9;
            for(int i=0;i<N;i++)
            {
                double Head=FVector::Dist(A,Nodes[i]);
                if(Head<.01 || !ClearPath(A,Nodes[i])) continue;
                for(int j=0;j<N;j++)
                {
                    double Length=Head+Cost[i][j]+Tail[j];
                    if(Length<Best) { Best=Length; Result=Nodes[i]; }
                }
            }
            return Result;
        }
    };
    const FRoomRoutes Routes;
}

AM1Arena::AM1Arena()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = nullptr;
    HUDClass = AM1Overlay::StaticClass();
}

void AM1Arena::BuildRoom()
{
    SetActorHiddenInGame(false);
    auto* Slate=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/M1/M_Slate.M_Slate"));
    auto* Flame=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/M1/M_Fire.M_Fire"));
    UStaticMesh* Shapes[]={
        LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")),
        LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")),
        LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cone.Cone"))};
    const FLinearColor Palette[]={
        {.052f,.066f,.088f},{.035f,.049f,.067f},{.014f,.016f,.026f},
        {.31f,.157f,.05f},{.085f,.083f,.098f},{.105f,.024f,.022f},
        {7.f,.62f,.055f},{22.f,5.f,.34f},{.27f,.088f,.021f}};
    // One batch per material and shape for the stonework and inlay.
    TMap<int32,UInstancedStaticMeshComponent*> Groups;
    auto Part=[&](FVector P,FVector Size,int Mat,int Form=0,double Yaw=0.,double Pitch=0.)
    {
        auto*& Batch=Groups.FindOrAdd(Mat*3+Form);
        if(!Batch)
        {
            Batch=NewObject<UInstancedStaticMeshComponent>(this);
            Batch->SetStaticMesh(Shapes[Form]);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetCastShadow(Mat<6);
            auto* M=UMaterialInstanceDynamic::Create(Mat>=6?Flame:Slate,this);
            M->SetVectorParameterValue(TEXT("Color"),Palette[Mat]);
            Batch->SetMaterial(0,M);
            Batch->RegisterComponent();
        }
        Batch->AddInstance(FTransform(FRotator(Pitch,Yaw,0),P,Size/100.),true);
    };
    FRandomStream R(81);
    Part({0,0,-27},{1560,2160,42},2);
    for(int i=-9;i<=9;i++)
        for(int j=-7;j<=7;j++)
            Part({i*80.,j*150.+(i%2)*50.,-6},{78.5,148,12},R.RandRange(0,1));
    // Concentric stone courses with a compass rose and brass hour marks.
    for(int k=0;k<5;k++)
    {
        double D=1060-k*18;
        Part({0,0,.35+k*.45},{D,D,.6},k==1?3:k==3?8:k==4?1:2,1);
    }
    for(int j=0;j<96;j++)
    {
        double A=360.*j/96;
        FVector Axis=FRotator(0,A,0).Vector();
        Part(Axis*459+FVector(0,0,3),{j%4?15.:49.,j%4?3.:6.,.8},j%4?3:8,0,A);
        if(j%6) continue;
        Part(Axis*233+FVector(0,0,3),{440,3,.6},2,0,A);
        if(j%12) continue;
        for(int S:{-1,1})
        {
            Part(Axis*208+FVector(0,0,3.5)+FRotator(0,A+90,0).Vector()*42*S,
                {331,5,1},3,0,A-S*15.);
            Part(Axis*398+FVector(0,0,4),{34,34,1},8,0,A+45);
        }
    }
    Part({0,0,4},{211,211,1},3,1);
    Part({0,0,5},{198,198,1},2,1);
    for(int i=0;i<2;i++) Part({0,0,6.+i},{115,115,.8},3,0,i*45.);
    Part({0,0,8},{102,102,1},2,1);

    auto Brazier=[&](FVector P)
    {
        Part(P+FVector(0,0,13),{104,104,26},2);
        Part(P+FVector(0,0,49),{68,68,55},4,1);
        Part(P+FVector(0,0,76),{88,88,12},3,1);
        Part(P+FVector(0,0,89),{99,99,17},2,1);
        Part(P+FVector(0,0,98),{81,81,5},6,1);
        for(int i=0;i<14;i++)
        {
            double A=i*360./14;
            FVector Axis=FRotator(0,A,0).Vector();
            Part(P+Axis*46+FVector(0,0,110),{9,9,44},2,2,A,-13);
            Part(P+Axis*R.FRandRange(0.f,31.f)+FVector(0,0,118),
                {18,18,R.FRandRange(37.f,95.f)},i%3?6:7,2,A,-9);
        }
        auto* L=GetWorld()->SpawnActor<APointLight>(P+FVector(0,0,162),FRotator::ZeroRotator);
        auto* Light=CastChecked<UPointLightComponent>(L->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetLightColor(FLinearColor(1,.22f,.038f));
        Light->SetCastShadows(false);
        Light->SetIntensity(2800);
        Light->SetAttenuationRadius(540);
        Fires.Add(Light);
    };
    for(int S:{-1,1})
    {
        for(int i=-8;i<=8;i++)
        {
            Part({S*770.,i*130.,21},{80,128,56},4);
            Part({S*770.,i*130.,51},{85,128,6},3);
            Part({S*770.,i*130.,65},{97,128,20},2);
        }
        for(int i=-5;i<=5;i++)
        {
            Part({i*140.,S*1060.,33},{138,58,80},4);
            Part({i*140.,S*1060.,77},{138,72,12},3);
        }
        for(int i=-2;i<=2;i++)
            Brazier({i*325.,S*1030.,0});
        for(int i=-1;i<=1;i++)
            Brazier({S*730.,i*710.,0});
        for(double D:{0.,15.})
        {
            Part({S*(650+D),0,1},{4,1920,2},3);
            Part({0,S*(944+D),1},{1334,4,2},3);
        }
    }
    for(const auto& P:Pillars)
    {
        Part(P+FVector(0,0,10),{146,146,20},2,1);
        Part(P+FVector(0,0,53),{112,112,76},4,1);
        for(double Z:{22.,80.,94.}) Part(P+FVector(0,0,Z),{126,126,7},3,1);
        Part(P+FVector(0,0,100),{110,110,6},2,1);
        for(int j=0;j<8;j++)
        {
            double Yaw=45.*j;
            FVector Axis=FRotator(0,Yaw,0).Vector();
            Part(P+Axis*54+FVector(0,0,50),{10,18,52},2,0,Yaw);
            Part(P+Axis*59+FVector(0,0,53),{2,4,25},6,0,Yaw);
            Part(P+Axis*32+FVector(0,0,104),{34,5,2},8,0,Yaw);
        }
    }
    // Pointed arches and recessed crimson banners beyond the north parapet.
    for(int i=-3;i<=3;i++)
    {
        FVector P(865,i*320.,0);
        for(int j=-1;j<=1;j++)
        {
            FVector Q=P+FVector(j==0?-20:0,j*33.,0);
            Part(Q+FVector(0,0,161),{46,46,343},j?2:4,1);
            for(double Z:{87.,103.,269.,305.}) Part(Q+FVector(0,0,Z),{55,55,10},3,1);
            Part(Q+FVector(0,0,375),{57,57,123},2,2);
        }
        if(i==3) continue;
        Part(P+FVector(25,160,176),{10,115,222},5);
        Part(P+FVector(16,160,178),{7,7,141},3);
        for(int S:{-1,1})
        {
            Part(P+FVector(9,160+S*21.,198),{5,59,5},3,0,90,-S*42.);
            Part(P+FVector(0,160+S*66.,305),{197,55,35},4,0,90,-S*47.);
        }
    }
    auto* Sun=GetWorld()->SpawnActor<ADirectionalLight>(FVector(0,0,800),FRotator(-53,36,0))->GetLightComponent();
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetLightColor(FLinearColor(.48f,.64f,1));
    Sun->SetIntensity(1.35f);
}

void AM1Arena::PlayCue(ECue Cue, float Volume, float Interval)
{
    const int Index = static_cast<int>(Cue);
    if(!Sounds[Index] || TestClock < NextCue[Index]) return;
    NextCue[Index] = TestClock + Interval;
    float Pitch=FMath::FRandRange(.96f,1.04f);
    if(Cue==ECue::Strike) Pitch*=Combo==0?.84f:(Combo==2?1.09f:1.f);
    if(Cue==ECue::Death && Hero.HP<=0) Pitch*=.76f;
    UGameplayStatics::PlaySound2D(this,Sounds[Index],Volume,Pitch);
    if(Demo) UE_LOG(LogTemp,Display,TEXT("M1 cue %s"),*Sounds[Index]->GetName());
}

void AM1Arena::BeginPlay()
{
    Super::BeginPlay();
    Resource=M1UI::Warden.Resource.Initial;
    Demo = FParse::Param(FCommandLine::Get(),TEXT("M1Test"));
    if(Demo)
    {
        int Cases=0;
        for(const FVector& P:Pillars)
        for(int i=0;i<16;i++)
        {
            FVector Axis=FRotator(0,i*22.5,0).Vector();
            FVector A=P-Axis*250, B=P+Axis*250;
            bool Pass=!ClearPath(A,B) && (Slide(A,Axis*285)-P).Size()>=Clearance-.001;
            for(int j=0;j<100 && !A.Equals(B,.01);j++)
            {
                FVector Next=A+(Routes.Next(A,B)-A).GetClampedToMaxSize(16.);
                Pass &= ClearPath(A,Next);
                A=Next;
            }
            if(Pass && A.Equals(B,.01)) Cases++;
        }
        UE_LOG(LogTemp,Display,TEXT("M1 routes %d/64"),Cases);
        ensure(Cases==64);
    }
    Recording = Demo && FParse::Param(FCommandLine::Get(),TEXT("M1Mix"));
    if(Recording) UAudioMixerBlueprintLibrary::StartRecordingOutput(this,12.f);
    LongTest = Demo && FParse::Param(FCommandLine::Get(),TEXT("M1Long"));
    PC = GetWorld()->GetFirstPlayerController();
    PC->bAutoManageActiveCameraTarget = false;
    PC->bShowMouseCursor = true;
    PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(-1020,0,1660),FRotator(-60,0,0));
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    Camera->GetCameraComponent()->SetFieldOfView(68);
    PC->SetViewTarget(Camera);
    BuildRoom();
    for(const TCHAR* Name : {TEXT("Strike"),TEXT("Dash"),TEXT("Hurt"),TEXT("Death"),TEXT("Nova")})
    {
        auto* Sound=LoadObject<USoundBase>(nullptr,*FString::Printf(TEXT("/Game/M1/Audio/%s.%s"),Name,Name));
        ensure(Sound);
        Sounds.Add(Sound);
    }
    for(const TCHAR* Name : {TEXT("Unarmed/MM_Idle"),TEXT("Unarmed/Jog/MF_Unarmed_Jog_Fwd"),
        TEXT("Unarmed/Attack/MM_Attack_01"),TEXT("Unarmed/Attack/MM_ChargedAttack"),
        TEXT("Unarmed/Jump/MM_Dash"),TEXT("Death/MM_Death_Back_01"),
        TEXT("Unarmed/Attack/MM_Attack_02"),TEXT("Unarmed/Attack/MM_Attack_03")})
    {
        FString Path = FString(TEXT("/Game/Characters/Mannequins/Anims/"))+Name;
        Clips.Add(LoadObject<UAnimSequence>(nullptr,*(Path+TEXT(".")+FPaths::GetCleanFilename(Path))));
    }
    auto* Model = LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    auto Create = [&](FM1Fighter& F)
    {
        F.Body = GetWorld()->SpawnActor<ASkeletalMeshActor>()->GetSkeletalMeshComponent();
        F.Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        F.Body->SetSkeletalMeshAsset(Model);
        const auto Tint = &F==&Hero ? FLinearColor(.072f,.48f,.68f) : FLinearColor(.55f,.035f,.02f);
        F.Body->SetVectorParameterValueOnMaterials(TEXT("Paint Tint"),FVector(Tint.R,Tint.G,Tint.B));
        Dress(F.Body,&F==&Hero);
        F.Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    };
    Create(Hero);
    Mobs.SetNum(8);
    for(auto& M : Mobs) Create(M);
    StartWave();
    UE_LOG(LogTemp,Display,TEXT("M1 started. Test=%d"),Demo);
}

void AM1Arena::Animate(FM1Fighter& F, int32 Index, float Rate)
{
    // Visual recoil never moves the collision centre or interrupts a command.
    float Recoil=F.HP>0 && F.Flash>.12f ? FMath::Sin((.28f-F.Flash)*PI/.16f) : 0;
    F.Body->SetWorldLocationAndRotation(F.P-F.Facing*(Recoil*11),F.Facing.Rotation()+FRotator(0,-90,Recoil*9));
    if(F.Clip == Index) return;
    F.Clip = Index;
    F.Body->PlayAnimation(Clips[Index],Index<2);
    F.Body->SetPlayRate(Rate);
}

void AM1Arena::StartWave()
{
    Wave++;
    Break = 0;
    Hero.HP = FMath::Min(100.f,Hero.HP+30);
    Target = -1;
    Goal = Hero.P;
    for(int i=0;i<Mobs.Num();i++)
    {
        auto& M = Mobs[i];
        M.HP = i<FMath::Min(Wave+2,8) ? 75 : 0;
        M.Body->SetVisibility(M.HP>0,true);
        M.Windup = M.Flash = 0;
        M.Recovery = .15f*i;
        double Angle = (i%2?-1:1)*((i+1)/2)*.79 + Wave*.27;
        M.P = FVector(565*FMath::Cos(Angle),770*FMath::Sin(Angle),0);
        if(FVector::Dist(M.P,Hero.P)<390) M.P *= -1;
        M.P=Inside(M.P);
        M.Facing = (Hero.P-M.P).GetSafeNormal();
        Animate(M,0);
    }
    UE_LOG(LogTemp,Display,TEXT("M1 wave %d HP %.0f kills %d"),Wave,Hero.HP,Kills);
}

void AM1Arena::Damage(FM1Fighter& F, float Amount)
{
    F.HP = FMath::Max(0.f,F.HP-Amount);
    if(&F==&Hero) PlayCue(ECue::Hurt,.86f,.15f);
    if(F.HP<=0) PlayCue(ECue::Death,&F==&Hero?.72f:.46f,.22f);
    F.Impact=F.P+FVector(0,0,99);
    F.LastDamage = Amount;
    F.Flash = .28f;
    if(F.HP<=0)
    {
        // Finish the collapse before the arena resets for the next wave.
        Animate(F,5,FMath::Max(1.f,Clips[5]->GetPlayLength()/1.35f));
        if(&F!=&Hero)
        {
            ++Kills;
            if(Target>=0 && &Mobs[Target]==&F) { Target=-1; Goal=Hero.P; }
        }
    }
    UE_LOG(LogTemp,Verbose,TEXT("M1 damage %.0f HP %.0f"),Amount,F.HP);
}

void AM1Arena::Controls(float Dt)
{
    FVector Ray=FVector::ZeroVector, Dir=FVector::ZeroVector;
    FVector Aim = Hero.P;
    const bool ValidAim=PC->DeprojectMousePositionToWorld(Ray,Dir) && Dir.Z < -.01;
    if(ValidAim)
        Aim = Ray - Dir*(Ray.Z/Dir.Z);
    Hover = -1;
    float Nearest = UE_BIG_NUMBER;
    int32 Close = -1;
    double Best = 60;
    for(int i=0;i<Mobs.Num();i++)
    {
        auto& M = Mobs[i];
        if(M.HP<=0) continue;
        float Dist = FVector::Dist(M.P,Hero.P);
        if(Dist<Nearest) { Nearest=Dist; Close=i; }
        double Cursor = ValidAim ? FMath::PointDistToSegment(Aim,M.P,M.P+FVector(Dir.X,Dir.Y,0)*(178/-Dir.Z)) : Best;
        if(ValidAim && Cursor<Best) { Best=Cursor; Hover=i; }
    }
    if(Target>=0 && Mobs[Target].HP<=0) Target=-1;
    const bool Click=PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
    if(Click) GroundDrag=Hover<0;
    if(ValidAim && (Click || (GroundDrag && PC->IsInputKeyDown(EKeys::LeftMouseButton))))
    {
        Target=Click?Hover:-1;
        Goal=Target>=0?Hero.P:Inside(Aim);
    }
    FVector Keys(PC->IsInputKeyDown(EKeys::W)-PC->IsInputKeyDown(EKeys::S),
                 PC->IsInputKeyDown(EKeys::D)-PC->IsInputKeyDown(EKeys::A),0);
    if(!Keys.IsZero()) { GroundDrag=false; Target=-1; Goal=Inside(Hero.P+Keys.GetSafeNormal()*480*Dt); }
    bool Stand=PC->IsInputKeyDown(EKeys::LeftShift) && PC->IsInputKeyDown(EKeys::LeftMouseButton);
    if(Stand) { GroundDrag=false; Target=-1; Goal=Hero.P; }
    if(PC->WasInputKeyJustPressed(EKeys::SpaceBar)) EvadeBuffer=.12f;
    bool Evade=EvadeBuffer>0;
    EvadeBuffer-=Dt;
    bool Cast=PC->WasInputKeyJustPressed(EKeys::RightMouseButton);
    // Test driver selects actions only. Movement, cooldowns, AI and damage use the live simulation.
    if(Demo && ((!LongTest && !FParse::Param(FCommandLine::Get(),TEXT("M1Defeat"))) || Restarts>0))
    {
        Target=Close;
        Cast=Nearest<240 && Elapsed>2;
        Evade=Elapsed>3 && FMath::Fmod(Elapsed,5.f)<.15f;
        Aim=Hero.P-Hero.Facing*200;
        // Cast on an empty floor, wait out cooldown, then attempt again before building rage.
        static const bool CheckResource=FParse::Param(FCommandLine::Get(),TEXT("M1ResourceCheck"));
        if(CheckResource && Elapsed<3.8f)
        {
            Target=-1;
            Goal=Hero.P;
            Cast=Elapsed<.1f || Elapsed>3.4f;
            if(Elapsed>3.6f && Elapsed-Dt<=3.6f)
            {
                ensure(Resource==0 && Pulse<=0 && Shortage>0);
                FScreenshotRequest::RequestScreenshot(TEXT("M1Shortage.png"),false,false);
            }
        }
    }
    if(Evade && Dodge<=0)
    {
        EvadeBuffer=0;
        GroundDrag=false;
        DashDir=Keys.IsZero()?(Aim-Hero.P).GetSafeNormal():Keys.GetSafeNormal();
        if(DashDir.IsNearlyZero()) DashDir=Hero.Facing;
        PlayCue(ECue::Dash,.66f);
        Dash=.19f;
        Dodge=DodgeCD;
        Swing=0;
        Target=-1;
        UE_LOG(LogTemp,Display,TEXT("M1 evade"));
    }
    if(Dash>0)
    {
        Hero.Facing=DashDir;
        Goal=Hero.P=Slide(Hero.P,DashDir*1500*FMath::Min(Dash,Dt));
        Animate(Hero,4,2.f);
        Dash-=Dt;
        return;
    }
    if(Cast && Pulse<=0 && !M1UI::Warden.Resource.TrySpend(Resource))
    {
        if(Demo && Shortage<=0) UE_LOG(LogTemp,Display,TEXT("M1 resource denied %d"),Resource);
        Shortage=.85f;
        Cast=false;
    }
    if(Cast && Pulse<=0)
    {
        Shortage=0;
        if(Demo) UE_LOG(LogTemp,Display,TEXT("M1 resource spent -> %d"),Resource);
        Origin=Hero.P;
        PlayCue(ECue::Nova,.68f);
        Pulse=PulseCD;
        Swing=.42f;
        int Hits=0;
        for(auto& M:Mobs)
            if(M.HP>0 && FVector::Dist(M.P,Origin)<=Radius)
            {
                Damage(M,48);
                if(M.HP>0)
                {
                    M.P=Slide(M.P,(M.P-Origin).GetSafeNormal()*110);
                    Animate(M,0);
                }
                M.Windup=0;
                M.Recovery=.5f;
                ++Hits;
            }
        Animate(Hero,3,Clips[3]->GetPlayLength()/.46f);
        UE_LOG(LogTemp,Display,TEXT("M1 nova hits %d"),Hits);
        return;
    }
    if(Swing>0 && (Target>=0 || Goal.Equals(Hero.P) || Stand || Swing>.27f))
    {
        Animate(Hero,Hero.Clip);
        return;
    }
    if(Stand)
    {
        double Reach=158;
        for(int i=0;i<Mobs.Num();++i)
        {
            double Range=FVector::Dist(Hero.P,Mobs[i].P);
            if(Mobs[i].HP>0 && Range<=Reach && ClearPath(Hero.P,Mobs[i].P))
            {
                Target=i;
                Reach=Range;
            }
        }
    }
    if(Target>=0)
    {
        auto& M=Mobs[Target];
        Hero.Facing=(M.P-Hero.P).GetSafeNormal();
        if(FVector::Dist(Hero.P,M.P)<=158 && ClearPath(Hero.P,M.P))
        {
            Goal=Hero.P;
            Swing=.43f;
            Hero.Clip=-1;
            if(Elapsed-LastPunch>.85f) Combo=0;
            const int Punch[]={2,6,7};
            int Clip=Punch[Combo];
            Combo=(Combo+1)%3;
            LastPunch=Elapsed;
            Animate(Hero,Clip,Clips[Clip]->GetPlayLength()/.46f);
            PlayCue(ECue::Strike,Combo==0?.76f:.57f);
            if(Stand) Target=-1;
            Damage(M,28);
            Resource=M1UI::Warden.Resource.OnHit(Resource);
            if(Resource>=M1UI::Warden.Resource.Cost) Shortage=0;
            if(Demo) UE_LOG(LogTemp,Display,TEXT("M1 resource gain -> %d"),Resource);
            UE_LOG(LogTemp,Display,TEXT("M1 strike HP %.0f"),M.HP);
            return;
        }
        if(!Stand) Goal=M.P;
        else Target=-1;
    }
    FVector Step=Keys.IsZero() ?
        (Routes.Next(Hero.P,Goal)-Hero.P).GetClampedToMaxSize(480*Dt) :
        Slide(Hero.P,Keys.GetSafeNormal()*480*Dt)-Hero.P;
    if(!Keys.IsZero()) Goal=Hero.P+Step;
    if(!Step.IsNearlyZero()) Hero.Facing=Step.GetSafeNormal();
    Hero.P+=Step;
    Animate(Hero,Step.IsNearlyZero()?0:1);
}

void AM1Arena::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!PC || !Camera) return;
    // Briefly exercise the help overlay during the short automated run.
    const bool HelpTest=Demo && !LongTest && Elapsed>6 && HelpTestFrames<6;
    if(HelpTest && ++HelpTestFrames==3)
        FScreenshotRequest::RequestScreenshot(TEXT("M1Help.png"),false,false);
    if((!Demo && PC->WasInputKeyJustPressed(EKeys::Tab)) ||
       (HelpTest && (HelpTestFrames==1 || HelpTestFrames==6)))
    {
        Help=!Help;
        Hero.Body->bPauseAnims=Help;
        for(auto& M:Mobs) M.Body->bPauseAnims=Help;
    }
    if(Help) return;
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Zoom=FMath::Max(.48f,Zoom-.08f);
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Zoom=FMath::Min(1.1f,Zoom+.08f);
    float Dt=FMath::Min(DeltaSeconds,.05f);
    Elapsed+=Dt;
    TestClock+=Dt;
    if(Recording && TestClock>10)
    {
        Recording=false;
        UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("M1Combat"),TEXT(""));
    }
    for(int i=0;i<Fires.Num();i++)
        Fires[i]->SetIntensity(2800+310*FMath::Sin(TestClock*9+i*17)+180*FMath::Sin(TestClock*23+i*5));
    if(Hero.HP<=0) Hero.Flash-=Dt;
    if(PC->WasInputKeyJustPressed(EKeys::R) || (Demo && (LongTest || FParse::Param(FCommandLine::Get(),TEXT("M1Defeat"))) && Hero.HP<=0 && Hero.Flash<-.8f))
    {
        UE_LOG(LogTemp,Display,TEXT("M1 restart at %.1f kills=%d hp=%.0f"),TestClock,Kills,Hero.HP);
        ++Restarts;
        Hero.Clip=-1;
        GroundDrag=false;
        Combo=0;
        LastPunch=EvadeBuffer=0;
        Hero.Facing=FVector::ForwardVector;
        Hero.P=FVector::ZeroVector;
        Hero.HP=100;
        Resource=M1UI::Warden.Resource.Initial;
        Shortage=0;
        Wave=Kills=0;
        Pulse=Dodge=Dash=Swing=Hero.Flash=Elapsed=0;
        StartWave();
    }
    if(Demo && TestClock>(LongTest?300.f:17.f))
    {
        UE_LOG(LogTemp,Display,TEXT("M1 test finished kills=%d wave=%d hp=%.0f"),Kills,Wave,Hero.HP);
        FGenericPlatformMisc::RequestExit(false);
        return;
    }
    if(Hero.HP<=0) return;
    Shortage-=Dt;
    Pulse-=Dt; Dodge-=Dt; Swing-=Dt; Hero.Flash-=Dt;
    Controls(Dt);
    int Alive=0;
    for(auto& M:Mobs)
    {
        M.Flash-=Dt;
        if(M.HP<=0) continue;
        ++Alive;
        M.Recovery-=Dt;
        if(M.Windup>0)
        {
            Animate(M,2);
            M.Windup-=Dt;
            if(M.Windup<=0)
            {
                if(Dodge<DodgeCD-.29f && ClearPath(M.P,Hero.P) && FVector::Dist(Hero.P,M.P+M.Facing*92)<103)
                    Damage(Hero,9);
                M.Recovery=.85f;
                if(Hero.HP<=0) break;
            }
            continue;
        }
        FVector Diff=Hero.P-M.P;
        M.Facing=Diff.GetSafeNormal();
        bool Visible=ClearPath(M.P,Hero.P);
        if(Diff.Size()<132 && Visible && M.Recovery<=0)
        {
            M.Windup=.62f;
            Animate(M,2,.62f);
            continue;
        }
        if(!Visible) M.Facing=(Routes.Next(M.P,Hero.P)-M.P).GetSafeNormal();
        FVector Velocity=(!Visible || Diff.Size()>105) ? M.Facing*(185+FMath::Min(Wave*8,80)) : FVector::ZeroVector;
        for(auto& Other:Mobs)
        {
            if(&M==&Other || Other.HP<=0) continue;
            FVector Offset=M.P-Other.P;
            Velocity+=Offset.GetSafeNormal()*FMath::Max(0.,99-Offset.Size())*6;
        }
        if(Diff.Size()<82) Velocity-=M.Facing*(82-Diff.Size())*10;
        M.P=Slide(M.P,Velocity*Dt);
        Animate(M,Velocity.Size()>35?1:0,.8f);
    }
    if(!Alive && (Break+=Dt)>1.6f) StartWave();
    if(Demo && !LongTest)
    {
        Zoom=Elapsed>4.3f && Elapsed<5.8f?.48f:1.f;
        if(Elapsed>4.8f && Elapsed-Dt<=4.8f)
            FScreenshotRequest::RequestScreenshot(TEXT("M1Detail.png"),false,false);
        if(Elapsed>16.85f && Elapsed-Dt<=16.85f)
            FScreenshotRequest::RequestScreenshot(TEXT("M1RavenLife.png"),false,false);
        if(Elapsed>2.3f && Elapsed-Dt<=2.3f)
            FScreenshotRequest::RequestScreenshot(TEXT("M1Skill.png"),false,false);
    }
    const float NearView=FMath::Clamp((1.f-Zoom)/.52f,0.f,1.f);
    Camera->SetActorLocation(FVector(-1020,0,1660)*Zoom+Hero.P*(.72f+.28f*NearView)+FVector(90*NearView,0,0));
    if(Demo && !Shot && Elapsed>.38f && (!LongTest || Restarts>0))
    {
        Shot=true;
        FScreenshotRequest::RequestScreenshot(TEXT("M1Look.png"),false,false);
    }
}

void AM1Overlay::DrawHUD()
{
    Super::DrawHUD();
    auto* G=GetWorld()->GetAuthGameMode<AM1Arena>();
    if(!Canvas || !G || !G->PC) return;
    if(!Raven) Raven=LoadObject<UTexture2D>(nullptr,TEXT("/Game/M1/UI/T_RavenHUD.T_RavenHUD"));
    if(!Raven) return;
    if(!ClassMarks) ClassMarks=LoadObject<UTexture2D>(nullptr,TEXT("/Game/M1/UI/T_ClassMarks.T_ClassMarks"));
    static const auto& Style=M1UI::Resolve(TEXT("warden"));
    static const FLinearColor Accent=FLinearColor::FromSRGBColor(FColor::FromHex(Style.Accent));
    float W=Canvas->SizeX,H=Canvas->SizeY,S=FMath::Clamp(FMath::Min(W/1400.f,H/780.f),.65f,1.65f);
    const FLinearColor Gold(1,.66f,.23f), Ice(.1f,.93f,1), Red(1,.12f,.055f);
    auto Ring=[&](FVector P,float R,FLinearColor C,float Weight=2,float Start=0,float Length=2*PI)
    {
        FVector Last=FVector::ZeroVector;
        for(int i=0;i<=56;i++)
        {
            float A=Start+Length*i/56;
            FVector V=Project(P+FVector(FMath::Cos(A)*R,FMath::Sin(A)*R,4));
            if(i) DrawLine(Last.X,Last.Y,V.X,V.Y,C,Weight*S);
            Last=V;
        }
    };
    // Embers rise from each bowl and dim as they leave the fire.
    for(int i=0;i<G->Fires.Num();i++)
    {
        for(int j=0;j<11;j++)
        {
            float Phase=i*73.f+j*13.7f;
            float T=FMath::Frac(Phase+G->TestClock*(.43f+.04f*j));
            FVector P=Project(G->Fires[i]->GetComponentLocation()+FVector(14*FMath::Sin(Phase),32*FMath::Cos(Phase+T*3),T*145-34));
            DrawLine(P.X,P.Y,P.X+1,P.Y+4*S,FLinearColor(1,.42f,.055f,1-T),1.6f*S);
        }
    }
    auto Impact=[&](const FM1Fighter& Fighter)
    {
        if(Fighter.Flash<=0) return;
        float T=1-Fighter.Flash/.28f;
        bool Fatal=Fighter.HP<=0;
        FLinearColor Color=&Fighter==&G->Hero?Red:(Fighter.LastDamage>30?Ice:Gold);
        Color.A=1-T*T;
        for(int j=0;j<(Fatal?18:9);j++)
        {
            FVector Axis=FRotator(18+11*(j%6),j*137.5,0).Vector();
            FVector Tip=Fighter.Impact+Axis*((Fatal?146:84)*FMath::Sqrt(T))-FVector(0,0,85*T*T);
            FVector A=Project(Tip),B=Project(Tip-Axis*(20*(1-T)));
            DrawLine(A.X,A.Y,B.X,B.Y,Color,2*S);
        }
    };
    Impact(G->Hero);
    for(int i=0;i<G->Mobs.Num();i++)
    {
        auto& M=G->Mobs[i];
        Impact(M);
        if(M.HP<=0) continue;
        Ring(M.P,51,i==G->Hover||i==G->Target?Gold:Red,i==G->Hover?4:1.5f);
        if(M.Windup>0)
        {
            FVector Danger=M.P+M.Facing*92;
            Ring(Danger,103,Red);
            Ring(Danger,103*(1-M.Windup/.62f),Gold,3);
        }
        FVector V=Project(M.P+FVector(0,0,206));
        if(V.Y<0 || V.Z<=0) continue;
        if(FMath::Abs(V.X-W*.5f)<210*S && V.Y<66*S) V.Y=66*S;
        DrawTexture(Raven,V.X-44*S,V.Y-4*S,88*S,15*S,0,885/1024.f,1,139/1024.f,FLinearColor::White,BLEND_Translucent);
        DrawRect(M.Flash>0?Gold:FLinearColor(.76f,.027f,.015f),V.X-30*S,V.Y+1.5f*S,60*S*M.HP/75,4*S);
    }
    auto& F=G->Hero;
    for(int Segment=0;Segment<4;++Segment)
    {
        float Angle=PI*.5f*Segment;
        Ring(F.P,56,FLinearColor(.25f,.82f,.95f,.84f),1.7f,Angle+.09f,PI*.5f-.18f);
        Ring(F.P,60,Gold,2.f,Angle-.05f,.1f);
    }
    if(G->Dash>0) Ring(F.P-G->DashDir*85,48,Ice);
    if(G->Pulse>PulseCD-.42f)
    {
        float T=(PulseCD-G->Pulse)/.42f;

        float Front=Radius*FMath::Sqrt(T);
        for(int j=0;j<12;j++)
        {
            float A=j*PI/6;
            Ring(G->Origin,Radius,FLinearColor(.9f,.69f,.34f,1-T),1.5f,A,.41f);
            Ring(G->Origin,Front,FLinearColor(.48f,.9f,1,1-T),4,A+T,.47f);
        }
        for(int j=0;j<72;j++)
        {
            FVector Axis=FRotator(0,j*137.5,0).Vector();
            FVector Tip=G->Origin+Axis*Front*(.74+.26*FMath::Cos(j*7.1))+FVector(0,0,65*FMath::Sin(T*PI));
            FVector V=Project(Tip), B=Project(Tip-Axis*(22+j%6*9));
            DrawLine(B.X,B.Y,V.X,V.Y,FLinearColor(.31f,.79f,1,(1-T)*.58f),1.7f*S);
            DrawRect(FLinearColor(.85f,1,1,1-T),V.X,V.Y,3*S,3*S);
        }
    }
    else if(G->Swing>0 && (F.Clip==2 || F.Clip==6 || F.Clip==7))
    {
        float T=1-G->Swing/.43f;
        float Angle=F.Facing.Rotation().Yaw*PI/180+(F.Clip==6?-1:1)*(T-.5f)*2;
        Ring(F.P+FVector(0,0,85),140,FLinearColor(1,.72f,.27f,1-T),3,Angle-.52f,1.04f);
    }
    else if(G->Target<0 && FVector::Dist(G->Goal,F.P)>30) Ring(G->Goal,21,Ice);
    if(F.Flash>0) DrawRect(FLinearColor(1,0,0,F.Flash*.4f),0,0,W,H);

    // Artwork uses a 1536 x 1024 transparent atlas. Positions below are in design pixels.
    const float X=W*.5f;

    if(!ResourceGlass) ResourceGlass=MakeGlass(Accent);
    const auto& Rules=Style.Resource;
    const bool Poor=G->Resource<Rules.Cost;
    auto Sprite=[&](float CX,float CY,float Width,float Height,float U,float V,float UW,float VH)
    {
        DrawTexture(Raven,CX-Width*S*.5f,CY-Height*S*.5f,Width*S,Height*S,
            U/1536.f,V/1024.f,UW/1536.f,VH/1024.f,FLinearColor::White,BLEND_Translucent);
    };
    auto Mark=[&](int Col,float CX,float CY,float Size)
    {
        if(ClassMarks) DrawTexture(ClassMarks,CX-Size*S/2,CY-Size*S/2,Size*S,Size*S,
            Col*.25f+.001f,Style.AtlasRow*.25f+.001f,.248f,.248f,FLinearColor::White,BLEND_Translucent);
    };
    if(G->Target>=0 && G->Mobs[G->Target].HP>0 && F.HP>0)
    {
        float Life=G->Mobs[G->Target].HP;
        Sprite(X,33*S,412,57,0,885,1536,139);
        DrawRect(FLinearColor(.21f,.006f,.008f),X-144*S,25*S,288*S*Life/75,16*S);
        DrawRect(FLinearColor(.61f,.023f,.012f),X-144*S,26*S,288*S*Life/75,5*S);
    }

    const float K=.51f, Y=H-86*S;
    Sprite(X,Y,1536*K,321*K,0,0,1536,321);
    // Darken only the empty part of each painted orb. Keep the outer metal untouched.
    auto Orb=[&](float Center,float Fill,FLinearColor Rim)
    {
        float CX=X+(Center-768)*K*S,CY=Y+10*K*S;
        float R=95*K*S;
        if(Center>768)
            DrawTexture(ResourceGlass,CX-R-1,CY-R-1,2*R+2,2*R+2,0,0,1,1,FLinearColor::White,BLEND_Translucent);
        float Level=(1-2*FMath::Clamp(Fill,0.f,1.f))*R;
        for(int J=0;J<2*R;J++)
        {
            float DY=J-R;
            if(DY>=Level) break;
            float Span=FMath::Sqrt(FMath::Max(0.f,R*R-DY*DY));
            DrawRect(FLinearColor(.003f,.004f,.009f,.83f),CX-Span,CY+DY,Span*2,1.f);
        }
        if(Fill>0 && Fill<1)
        {
            float Span=FMath::Sqrt(FMath::Max(0.f,R*R-Level*Level));
            DrawLine(CX-Span,CY+Level,CX+Span,CY+Level,Rim,1.4f*S);
        }
    };
    Orb(296,F.HP/100,Red);
    Orb(1240,float(G->Resource)/Rules.Max,Accent);

    // Keep keycaps readable even when the underlying skill is on cooldown.
    auto Keycap=[&](float CX,float CY,const FString& Key)
    {
        float TW,TH;
        const float Scale=FMath::Max(1.f,S*1.05f);
        GetTextSize(Key,TW,TH,GEngine->GetMediumFont(),Scale);
        float BW=FMath::Max(40*S,TW+12*S),BH=TH+5*S;
        DrawRect(FLinearColor(.52f,.31f,.12f),CX-BW/2,CY-BH/2,BW,BH);
        DrawRect(FLinearColor(.012f,.009f,.007f),CX-BW/2+S,CY-BH/2+S,BW-2*S,BH-2*S);
        DrawText(Key,FLinearColor(1,.86f,.58f),CX-TW/2,CY-TH/2,GEngine->GetMediumFont(),Scale);
    };
    auto Slot=[&](float DX,int Index,float U,float Time,float Max,const TCHAR* Key)
    {
        const float CX=X+DX*S,CY=Y+14*S;
        if(ClassMarks) Mark(Index+1,CX,CY,59);
        else Sprite(CX,CY,59,59,U,527,344,329);
        const bool Locked=Index==1 && Poor;
        if(Locked) DrawRect(FLinearColor(.008f,.004f,.003f,.7f),CX-27*S,CY-27*S,54*S,54*S);
        if(Time>0)
        {
            float Shade=54*FMath::Clamp(Time/Max,0.f,1.f);
            DrawRect(FLinearColor(.001f,.002f,.008f,.79f),CX-27*S,CY+(27-Shade)*S,54*S,Shade*S);
            DrawRect(Gold,CX-26*S,CY+(27-Shade)*S,52*S,S);
        }
        if(Locked && G->Shortage>0)
            DrawRect(FLinearColor(1,.23f,.025f,G->Shortage*.45f),CX-27*S,CY-27*S,54*S,54*S);
        Keycap(CX,CY+35*S,Key);
    };
    Slot(-96,0,187,G->Swing,.43f,TEXT("左键"));
    Slot(0,1,596,G->Pulse,PulseCD,TEXT("右键"));
    Slot(96,2,1006,G->Dodge,DodgeCD,TEXT("空格"));
    for(int D:{-1,1})
    {
        float CX=X+D*48*S;
        for(int T:{-1,1})
        {
            DrawLine(CX,Y-7*S,CX+T*5*S,Y+14*S,Gold,S);
            DrawLine(CX,Y+35*S,CX+T*5*S,Y+14*S,Gold,S);
        }
    }
    if(G->Help || F.HP<=0)
    {
        float Shade=G->Help?.58f:.58f*FMath::Clamp((.28f-F.Flash)/.85f,0.f,1.f);
        DrawRect(FLinearColor(.002f,.001f,.005f,Shade),0,0,W,H);
        const float Mid=H*.5f;
        Sprite(X,Mid,484,59,0,322,1536,187);
        Keycap(X,Mid+43*S,G->Help?TEXT("Tab"):TEXT("R"));
        if(G->Help)
        {
            for(int D:{-1,1}) DrawRect(Gold,X+(D*6-3)*S,Mid-7*S,6*S,20*S);
        }
        else
        {
            // Broken red seal on defeat.
            for(int D:{-1,1})
                DrawLine(X-10*S,Mid+(3+10*D)*S,X+10*S,Mid+(3-10*D)*S,Red,4*S);
        }
    }
}
