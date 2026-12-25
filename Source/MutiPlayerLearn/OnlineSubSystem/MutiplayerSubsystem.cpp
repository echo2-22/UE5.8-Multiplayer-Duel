// Fill out your copyright notice in the Description page of Project Settings.


#include "MutiplayerSubsystem.h"

#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "GameFramework/GameUserSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"


void UMutiplayerSubsystem::Print(FString message, FColor color, float showTime, int32 inkey)
{
	// Screen debug messages disabled; keep the log line for debugging.
	UE_LOG(LogTemp, Warning, TEXT("%s"), *message);
}



UMutiplayerSubsystem::UMutiplayerSubsystem()
{
	CreateServerAfterDestroy=false;
	DestroyServerName = "";
	ServerNameToFind = "";
	MySessionName = FName("");
	ServerPath = "";
	
}

void UMutiplayerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	SetGameScreen(720,480);
	Print("Subsystem Init");

	// 诊断:确认 GameNetDriver 定义是否真的指向 SteamSockets,以及类能否加载/可用
	if (GEngine)
	{
		const bool bShortNameRegistered = FPackageName::FindScriptPackageName(FName("SteamSockets")) != nullptr;
		Print(FString::Printf(TEXT("[NetDriverDiag] ShortScriptPackage SteamSockets=%s"), bShortNameRegistered ? TEXT("Registered") : TEXT("Missing")));

		for (const FNetDriverDefinition& Def : GEngine->NetDriverDefinitions)
		{
			UClass* DriverClass = StaticLoadClass(UNetDriver::StaticClass(), nullptr, *Def.DriverClassName.ToString(), nullptr, LOAD_Quiet);
			const bool bAvailable = DriverClass != nullptr && DriverClass->GetDefaultObject<UNetDriver>()->IsAvailable();
			Print(FString::Printf(TEXT("[NetDriverDiag] %s -> %s (fallback %s) Load=%s Available=%s"),
				*Def.DefName.ToString(),
				*Def.DriverClassName.ToString(),
				*Def.DriverClassNameFallback.ToString(),
				DriverClass ? TEXT("OK") : TEXT("NULL"),
				bAvailable ? TEXT("Yes") : TEXT("No")));
		}
	}

	IOnlineSubsystem* Subsystem=IOnlineSubsystem::Get();
	if (Subsystem)
	{
		FString SystemName=Subsystem->GetSubsystemName().ToString();
		Print(SystemName);
		
		SessionInterface =Subsystem->GetSessionInterface();
		
		if (SessionInterface.IsValid())
		{
			Print("SessionInterface IsValid");
			// 会话创建完成回调
			SessionInterface->OnCreateSessionCompleteDelegates.AddUObject(this,&UMutiplayerSubsystem::OnCreateSessionComplete);
			SessionInterface->OnDestroySessionCompleteDelegates.AddUObject(this,&UMutiplayerSubsystem::OnDestroySessionComplete);
			// 查询会话回调
			SessionInterface->OnFindSessionsCompleteDelegates.AddUObject(this,&UMutiplayerSubsystem::OnFindSessionComplete);
			// 加入会话完成回调
			SessionInterface->OnJoinSessionCompleteDelegates.AddUObject(this,&UMutiplayerSubsystem::OnJoinSessionComplete);
			
			
		}
		
	}
}

void UMutiplayerSubsystem::Deinitialize()
{
	Super::Deinitialize();
	Print("Subsystem Deinit");

	
}

void UMutiplayerSubsystem::CreateServer(FString ServerName,FString _ServerPath)
{
	if (ServerName.IsEmpty())
	{
		Print("Server Name Cannot be Empty");
		return;
	}
	ServerPath = _ServerPath;
	// 记录房间号(原有建房流程不变,仅额外保存一份给对局 GameState 展示)
	CurrentRoomCode = ServerName;

	MySessionName = FName("Mutiplayer Session");
	// 根据名字获取会话
	FNamedOnlineSession* ExistingSession = SessionInterface->GetNamedSession(MySessionName);
	if(ExistingSession)
	{
		Print(FString::Printf(TEXT("Session With Name %s Exists,Need Destroy it"),*MySessionName.ToString()));
		CreateServerAfterDestroy = true;
		DestroyServerName = ServerName;
		
		SessionInterface->DestroySession(MySessionName);
		return;
		
	}
	
	FOnlineSessionSettings SessionSettings;
	SessionSettings.bAllowJoinInProgress=true; //允许加入
	SessionSettings.bIsDedicated=false; //是否专用
	SessionSettings.bShouldAdvertise=true; //广播
	SessionSettings.NumPublicConnections=2; //公开席位,1v1 最大 2 人
	SessionSettings.NumPrivateConnections=0; //私有席位(需邀请)
	// SessionSettings.bUseLobbiesVoiceChatIfAvailable=true; 
	SessionSettings.bUseLobbiesIfAvailable = true;
	SessionSettings.bUsesPresence=true; //跨区域
	SessionSettings.bAllowJoinViaPresence=true; //允许通过在线加入
	// 把服务器名写进大厅元数据(Steam 侧键为 ServerName_s),搜索时按它过滤
	SessionSettings.Set(FName("ServerName"), ServerName, EOnlineDataAdvertisementType::ViaOnlineService);
	
	bool isLan =false;
	if(IOnlineSubsystem::Get()->GetSubsystemName()=="NULL")
	{
		
		isLan=true;
		
	}
	SessionSettings.bIsLANMatch=isLan; //允许局域网
	// 将服务器名字存入sessi
	SessionSettings.Set(FName("SERVER_NAME"),ServerName,EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	
	SessionInterface->CreateSession(0,MySessionName,SessionSettings);
	
	Print("Server Create Finish");
	
}



void UMutiplayerSubsystem::OnCreateSessionComplete(FName SessionName, bool WasSuccessful)
{
	if (!WasSuccessful)
	{
		Print("Session Create Fail");
		return;
		
	}
	GetWorld()->ServerTravel(ServerPath);
	
}

void UMutiplayerSubsystem::OnDestroySessionComplete(FName SessionName, bool WasSuccessful)
{
	if (CreateServerAfterDestroy)
	{
		CreateServerAfterDestroy = false;
		CreateServer(DestroyServerName,ServerPath);
		
	}
}



void UMutiplayerSubsystem::OnFindSessionComplete(bool WasSuccessful)
{
	if (!WasSuccessful)
	{
		Print("Find Session Fail (timeout or platform error)");
		return;
	}
	TArray<FOnlineSessionSearchResult> Results = SessionSearch->SearchResults;
	FOnlineSessionSearchResult* CurrentResult = NULL;
	
	if (Results.Num()>0)
	{
		Print(FString::Printf(TEXT("Find %d Session"),Results.Num()));
		// 遍历返回结果
		for (FOnlineSessionSearchResult Result:Results)
		{
			if (Result.IsValid())
			{
				FString ServerName = "NONE";
				Result.Session.SessionSettings.Get(FName("SERVER_NAME"), ServerName);
				
				Print(FString::Printf(TEXT("Find Server Name:%s"),*ServerName),FColor::Red,5.0f);
				if (ServerNameToFind.Equals(ServerName))
				{
					Print("Find Server Success!!!!",FColor::Green,5.0f);
					CurrentResult = &Result;
					
					break;
				}
			}
				
		}
			
		if (CurrentResult)
		{
			SessionInterface->JoinSession(0,MySessionName,*CurrentResult);
			
		}
		
	}else
	{
		Print("Find 0 Session");
	}
	
		
	
}

void UMutiplayerSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	if (Result != EOnJoinSessionCompleteResult::Success)//表示加入失败
	{
		Print(FString::Printf(TEXT("Join Session Fail,Result:%d"),(int32)Result),FColor::Red,5.0f);
		return;
	}
	
	FString Address = "";
	// 大厅会话解析出来的是 steam.<主机SteamID>:7777,只能由 SteamSocketsNetDriver 连接
	if (!SessionInterface->GetResolvedConnectString(SessionName,Address))
	{
		Print("Get Resolved Connect String Fail",FColor::Red,5.0f);
		return;
	}
	
	APlayerController*PlayerController = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PlayerController)
	{
		Print("No Local PlayerController,Can not Travel",FColor::Red,5.0f);
		return;
	}
	
	Print(FString::Printf(TEXT("Join Game Success,Travelling To %s"),*Address),FColor::Green,5.0f);
	PlayerController->ClientTravel(Address,ETravelType::TRAVEL_Absolute);
}

void UMutiplayerSubsystem::SetGameScreen(float x, float y)
{
	UGameUserSettings*UserSettings = GEngine->GetGameUserSettings();
	UserSettings->SetScreenResolution(FIntPoint(x,y));
	UserSettings->SetFullscreenMode(EWindowMode::Windowed);
	UserSettings->ApplySettings(true);
	
}

void UMutiplayerSubsystem::FindServer(FString ServerName)
{
	if (ServerName.IsEmpty())
	{
		Print("ServerName Can not be Empty");
		
	}
	SessionSearch=  MakeShareable(new FOnlineSessionSearch());
	 bool IsLan=false;
	if (IOnlineSubsystem::Get()->GetSubsystemName()=="NULL")
	{
		IsLan=true;
	}
	SessionSearch->bIsLanQuery=IsLan;
	SessionSearch->MaxSearchResults=999;
	SessionSearch->QuerySettings.Set(SEARCH_LOBBIES,true,EOnlineComparisonOp::Equals);
	// 只返回元数据里 ServerName 匹配的大厅,避免被 AppId 480 公共测试环境的其他大厅淹没
	SessionSearch->QuerySettings.Set(FName("ServerName"), ServerName, EOnlineComparisonOp::Equals);
	
	ServerNameToFind = ServerName;
	CurrentRoomCode = ServerName;
	
	SessionInterface->FindSessions(0,SessionSearch.ToSharedRef());
	
	
	
}
