@echo off
rem 3D 에셋 전체 재생성 (.blend / export/*.glb / previews/*.png)
set BLENDER="C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
cd /d "%~dp0scripts"
%BLENDER% --background --factory-startup --python build_npc.py
%BLENDER% --background --factory-startup --python build_monsters.py
%BLENDER% --background --factory-startup --python build_house_kit.py
del /q "%~dp0*.blend1" 2>nul
rem 게임 스프라이트: 3D 에셋을 게임 카메라로 렌더 → 시트 → Tools/asset_gen/blender_index.py
%BLENDER% --background --factory-startup --python render_sprites.py
python pack_sprites.py
