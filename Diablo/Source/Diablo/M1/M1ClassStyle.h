#pragma once

#include "CoreMinimal.h"

namespace M1UI
{
    enum class EMeter : uint8 { Pool, Pips };
    struct FResourceRules
    {
        int32 Max, Initial, Gain, Cost;
        constexpr int32 OnHit(int32 Value) const { return Value+Gain>Max?Max:Value+Gain; }
        constexpr bool TrySpend(int32& Value) const
        {
            if(Value<Cost) return false;
            Value-=Cost;
            return true;
        }
    };

    struct FClassStyle
    {
        const TCHAR* Id;
        const TCHAR* Name;
        const TCHAR* Role;
        const TCHAR* Accent;
        const TCHAR* MeterLabel;
        EMeter Meter;
        const TCHAR* Skills[3];
        int32 AtlasRow;
        bool Enabled;
        FResourceRules Resource;
    };

    // Stable IDs and explicit rows keep future art independent of the active class.
    inline constexpr FClassStyle Styles[] = {
        {TEXT("warden"), TEXT("铁卫"), TEXT("重甲近战"), TEXT("FF881F"), TEXT("怒气"), EMeter::Pool, {TEXT("铁拳"), TEXT("震荡"), TEXT("闪避")}, 0, true, {100,40,12,40}},
        {TEXT("arcanist"), TEXT("星术师"), TEXT("远程法术"), TEXT("CC96FF"), TEXT("法力"), EMeter::Pool, {TEXT("星矢"), TEXT("雷涡"), TEXT("跃迁")}, 1, false, {100,100,10,25}},
        {TEXT("ranger"), TEXT("林地游侠"), TEXT("机动射击"), TEXT("A6E56D"), TEXT("专注"), EMeter::Pool, {TEXT("速射"), TEXT("箭雨"), TEXT("翻跃")}, 2, false, {100,100,15,25}},
        {TEXT("binder"), TEXT("召魂师"), TEXT("亡灵召唤"), TEXT("FF7891"), TEXT("魂印"), EMeter::Pips, {TEXT("魂爪"), TEXT("唤骨"), TEXT("雾遁")}, 3, false, {4,4,1,1}},
    };

    inline constexpr auto& Warden=Styles[0];
    static_assert([]{
        auto Rules=Warden.Resource;
        int32 V=Rules.Initial;
        if(!Rules.TrySpend(V) || V!=0 || Rules.TrySpend(V)) return false;
        for(int I=0;I<3;++I) V=Rules.OnHit(V);
        if(Rules.TrySpend(V) || V!=36) return false;
        V=Rules.OnHit(V);
        return Rules.TrySpend(V) && V==8 && Rules.OnHit(99)==100;
    }());

    inline const FClassStyle& Resolve(FName Id)
    {
        for(const auto& Style : Styles)
            if(Style.Enabled && Id==FName(Style.Id)) return Style;
        return Styles[0];
    }
}
