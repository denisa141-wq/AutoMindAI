# AutoMindAICompanion — UE 5.6 bootstrap

Standalone Unreal Engine 5.6 project structure for the optional avatar process.

Current scope: project/module skeleton and WebSockets + JSON dependencies only. The existing Qt host already owns the localhost WebSocket server and ephemeral token. The next implementation step is the UE WebSocket client and a tested auth/ready handshake.

No MetaHuman asset is bundled yet. No Unreal build is claimed: the current GitHub CI runner does not have Unreal Engine installed. Open the .uproject with UE 5.6 on a Windows development machine to generate project files and compile.