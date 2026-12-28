#include "M1Arena.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // Each profile is swept in reference-pose space. The finished part follows one bone.
    struct FSectionRing
    {
        double Z, Width, Depth, Forward=0, Side=0;
    };

    struct FArmorPart
    {
        UProceduralMeshComponent* Mesh;
        FVector Center;
        int Section=0;
        void Loft(UMaterialInterface* Mat, std::initializer_list<FSectionRing> Profile, int N=10)
        {
            TArray<FVector> Points,Normals;
            TArray<int32> Tris;
            auto Face=[&](FVector A,FVector B,FVector C)
            {
                int K=Points.Num();
                FVector Normal=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
                Points.Append({A,B,C});
                Normals.Append({Normal,Normal,Normal});
                Tris.Append({K,K+2,K+1,K,K+1,K+2});
            };
            auto Point=[&](const FSectionRing& L,int J)
            {
                double Angle=J*2*PI/N;
                return Center+FVector(L.Side+L.Width*FMath::Cos(Angle),L.Forward+L.Depth*FMath::Sin(Angle),L.Z);
            };
            auto* First=Profile.begin();
            for(auto* L=First;L+1<Profile.end();++L)
            {
                for(int J=0;J<N;++J)
                {
                    FVector A=Point(*L,J),B=Point(*L,J+1),C=Point(L[1],J+1),D=Point(L[1],J);
                    Face(A,B,C); Face(A,C,D);
                    if(L==First) Face(Point(*L,0),B,A);
                    if(L+2==Profile.end()) Face(Point(L[1],0),D,C);
                }
            }
            Mesh->CreateMeshSection_LinearColor(Section,Points,Tris,Normals,{}, {}, {},false);
            Mesh->SetMaterial(Section++,Mat);
        }
    };
}

void AM1Arena::Dress(USkeletalMeshComponent* Body,bool Player)
{
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Fire=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/M1/M_Fire.M_Fire"));
    auto Paint=[&](FLinearColor Color,bool Glow=false)
    {
        auto* M=UMaterialInstanceDynamic::Create(Glow?Fire:Base,Body);
        M->SetVectorParameterValue(TEXT("Color"),Color);
        return M;
    };
    auto* Plate=Paint(Player?FLinearColor(.035f,.16f,.24f):FLinearColor(.22f,.019f,.018f));
    auto* Trim=Paint(Player?FLinearColor(.94f,.54f,.16f):FLinearColor(.4f,.16f,.073f));
    auto* Iron=Paint({.026f,.029f,.045f});
    auto* Horn=Paint(Player?FLinearColor(.63f,.83f,1):FLinearColor(.53f,.34f,.19f));
    auto* Light=Paint(Player?FLinearColor(.05f,2.4f,4):FLinearColor(5,.18f,.01f),true);
    const auto& Skeleton=Body->GetSkeletalMeshAsset()->GetRefSkeleton();
    auto Piece=[&](FName Bone)
    {
        int I=Skeleton.FindBoneIndex(Bone);
        check(I!=INDEX_NONE);
        FTransform Ref=Skeleton.GetRefBonePose()[I];
        while((I=Skeleton.GetParentIndex(I))!=INDEX_NONE)
            Ref=Ref*Skeleton.GetRefBonePose()[I];
        auto* Mesh=NewObject<UProceduralMeshComponent>(Body->GetOwner());
        Mesh->SetupAttachment(Body,Bone);
        Mesh->SetRelativeTransform(Ref.Inverse());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->RegisterComponent();
        return FArmorPart{Mesh,Ref.GetLocation()};
    };
    auto Head=Piece(TEXT("head"));
    Head.Loft(Iron,{{-5,11,12,3},{8,13,15,3},{19,10,11,2}});
    Head.Loft(Plate,{{7,14,16,3},{15,14,15,2},{21,9,11},{24,2,3}});
    Head.Loft(Trim,{{6,14,16,3},{9,15,17,3}});
    Head.Loft(Light,{{2,10,3,16},{5,11,3,16}},8);
    Head.Loft(Trim,{{-7,1,2,16},{8,3,3,18},{22,1,2,7}},4);
    auto Chest=Piece(TEXT("spine_05"));
    Chest.Loft(Plate,{{-29,17,15,1},{-12,26,19,2},{1,26,18,1},{8,16,15}});
    Chest.Loft(Trim,{{-11,26,20,2},{-8,28,20,2}});
    Chest.Loft(Iron,{{1,22,18},{11,19,16}});
    Chest.Loft(Trim,{{10,20,17},{13,21,18}});
    Chest.Loft(Light,{{-16,1,2,21},{-6,6,4,21},{2,1,2,19}},4);
    auto Belt=Piece(TEXT("pelvis"));
    Belt.Loft(Plate,{{-16,26,21},{1,22,17},{11,18,16}});
    Belt.Loft(Trim,{{6,21,18},{11,20,17}});
    Belt.Loft(Iron,{{-34,13,3,21},{4,11,4,16}},6);
    if(Player)
    {
        // Split mantle with a contrasting embroidered spine.
        Chest.Loft(Plate,{{-58,29,4,-32},{-23,22,5,-20},{5,25,6,-13}},8);
        Chest.Loft(Trim,{{-59,30,5,-32},{-55,30,5,-31}},8);
        Chest.Loft(Light,{{-49,1,1,-35},{-20,3,2,-25},{2,1,1,-19}},4);
    }
    for(int Sign:{-1,1})
    {
        double S=Sign;
        if(Player)
        {
            Head.Loft(Trim,{{6,4,6,0,11*S},{19,5,6,-5,16*S},{33,1,1,-12,21*S}},6);
            Head.Loft(Horn,{{11,3,5,0,14*S},{22,3,6,-6,19*S},{29,.3,.3,-17,24*S}},5);
        }
        else
            Head.Loft(Horn,{{6,7,8,0,9*S},{11,6,6,-1,21*S},{23,4,4,-5,29*S},{38,.4,.4,3,24*S}},7);
        auto Shoulder=Piece(Sign>0?TEXT("upperarm_l"):TEXT("upperarm_r"));
        Shoulder.Loft(Iron,{{-17,16,17},{-3,20,21},{7,15,16}});
        Shoulder.Loft(Trim,{{-7,20,22},{-3,22,23}});
        Shoulder.Loft(Plate,{{-3,22,23},{9,19,19},{16,10,11},{18,4,5}},8);
        Shoulder.Loft(Trim,{{10,19,19},{13,17,17}},8);
        if(Player)
            Shoulder.Loft(Light,{{15,8,8},{20,5,5},{22,1,1}},6);
        else
            for(int K:{-1,1})
                Shoulder.Loft(Iron,{{5,9,9,7.*K,0},{16,6,6,9.*K,5*S},{32,.3,.3,13.*K,16*S}},5);
        auto Glove=Piece(Sign>0?TEXT("hand_l"):TEXT("hand_r"));
        Glove.Loft(Plate,{{-11,9,11},{0,11,12},{10,10,11}},8);
        Glove.Loft(Trim,{{5,12,13},{9,12,13}},8);
        auto Boot=Piece(Sign>0?TEXT("foot_l"):TEXT("foot_r"));
        Boot.Loft(Iron,{{-7,10,17,6},{2,10,18,6},{11,9,10}},8);
        Boot.Loft(Trim,{{8,10,12},{12,10,11}},8);
    }
}
