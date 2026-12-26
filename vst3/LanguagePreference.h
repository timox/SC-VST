#pragma once
#include "Language.h"
#include <windows.h>
namespace timox::scfx {
inline constexpr wchar_t uiLanguageKey[]=L"Software\\Timox\\SCFX";
inline bool readUiFrench() {
    DWORD value=0,size=sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER,uiLanguageKey,L"French",RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS && value==1;
}
inline bool saveUiFrench(bool french) {
    const DWORD value=french?1:0;
    return RegSetKeyValueW(HKEY_CURRENT_USER,uiLanguageKey,L"French",REG_DWORD,&value,sizeof value)==ERROR_SUCCESS;
}
struct UiCaption {int id;const char* fr;};
inline constexpr UiCaption uiCaptions[]={
    {250,"SC FX   /   DIRECT"},
    {270,"Principal"},
    {271,"Presets"},
    {272,"SC"},
    {273,"TimoxVasio"},
    {236,"SC arrêté"},
    {230,"Syntaxe du VST"},
    {233,"Fonction"},
    {234,"Fiche DSP"},
    {238,"Aide SC"},
    {240,"Lire la page SC"},
    {241,"Détail de l’argument"},
    {321,"Nom"},
    {323,"Minimum"},
    {325,"Maximum"},
    {327,"Ajouter"},
    {328,"Modifier"},
    {329,"Retirer"},
    {330,"▲"},
    {331,"▼"},
    {332,"Régénérer les variables"},
    {242,"Sortie du compilateur"},
    {243,"Notes d’écoute"},
    {209,"Évaluer le code"},
    {343,"Charger et jouer"},
    {245,"Dry/Wet"},
    {251,"Profil des réglages"},
    {252,"◀"},
    {253,"▶"},
    {235,"CPU DSP  —     /     0 UGens"},
    {263,"TimoxVasio   ·   source et destination de la fonction"},
    {264,"IN"},
    {266,"OUT"},
    {215,"Appliquer IN/OUT"},
    {280,"Preset"},
    {202,"Charger"},
    {203,"Sauver"},
    {281,"Gérer…"},
    {282,"Rechercher"},
    {285,"Nom"},
    {287,"Sauver sous ce nom"},
    {288,"Dupliquer"},
    {289,"Renommer"},
    {290,"Supprimer"},
    {291,"Ouvrir le dossier"},
    {300,"SuperCollider dans le plug-in"},
    {208,"Start SC"},
    {210,"Stop"},
    {302,"Signal de test 440 Hz"},
    {304,"Ouvrir le journal"},
    {207,"Lancer SC au chargement"},
    {310,"TimoxVasio"},
    {315,"Routes déployées dans TimoxVasio"},
    {316,"Client TimoxVasio de cette piste"},
    {260,"Mesurer la latence"},
    {313,"Ouvrir TimoxVasio"},
    {314,"Actualiser"},
};
}
