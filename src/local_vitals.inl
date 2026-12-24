// Scoped to the active player. Off/switch restores only settings this feature changed.
Ped godOwner{}, staminaOwner{};
bool oldDamage=true, savedRate=false;
float oldRate=1.f;
void guardTick(Ped p,bool frame) {
    if (godOwner.valid() && (!S.god || p!=godOwner)) {
        if (game::exists(godOwner)) {
            ENTITY::SET_ENTITY_INVINCIBLE(godOwner, FALSE);
            ENTITY::SET_ENTITY_CAN_BE_DAMAGED(godOwner, oldDamage);
        }
        godOwner=Ped{};
    }
    if (staminaOwner.valid() && (!S.stamina || p!=staminaOwner)) {
        if (savedRate && game::exists(staminaOwner) && PED::_GET_STAMINA_DEPLETION_MULTIPLIER(staminaOwner)==0.f)
            PED::_SET_STAMINA_DEPLETION_MULTIPLIER(staminaOwner,oldRate);
        staminaOwner=Ped{};
        savedRate=false;
    }
#ifdef _WIN32
    localGuard::track(S.stamina && p.valid());
#endif
    if (!frame || !p.valid()) return;
    if (S.god) {
        if (godOwner!=p) {
            oldDamage=!game::nativeOk(0x0D0FFA028A20618Cull) || ENTITY::GET_ENTITY_CAN_BE_DAMAGED(p);
            godOwner=p;
        }
        ENTITY::SET_ENTITY_INVINCIBLE(p,TRUE);
        ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p,FALSE);
        const int hp=ENTITY::GET_ENTITY_HEALTH(p), mx=ENTITY::GET_ENTITY_MAX_HEALTH(p,FALSE);
        if (hp>0 && hp<mx && !PED::IS_PED_DEAD_OR_DYING(p,TRUE))
            ENTITY::SET_ENTITY_HEALTH(p,mx,Entity{},FALSE,FALSE);
    }
    if (!S.stamina) return;
    if (staminaOwner!=p) {
        staminaOwner=p;
        if (game::nativeOk(0xA65F76A47DA0922Aull) && game::nativeOk(0x7A276DB410A5C2DDull)) {
            oldRate=PED::_GET_STAMINA_DEPLETION_MULTIPLIER(p);
            savedRate=std::isfinite(oldRate) && oldRate>=0.f && oldRate<=100.f;
        }
    }
    if (savedRate) PED::_SET_STAMINA_DEPLETION_MULTIPLIER(p,0.f);
    PED::_RESTORE_PED_STAMINA(p,1000.f);
}
