// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MutiplayerSubsystem.generated.h"

/**
 * 
 */
UCLASS()
class MUTIPLAYERLEARN_API UMutiplayerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
	
public:
	UMutiplayerSubsystem();
	
	virtual  void Initialize(FSubsystemCollectionBase& Collection) override ;
	virtual  void Deinitialize() override;
	
	void Print(FString message, FColor color=FColor::MakeRandomColor(),float showTime=2.0f,int32 inkey=-1);
	
	/** 最近一次建房/加入使用的房间号(来自原有流程的 ServerName),只读给对局大厅显示用 */
	FString GetCurrentRoomCode() const { return CurrentRoomCode; }

	void CreateServer(FString ServerName, FString _ServerPath);


	UFUNCTION(BlueprintCallable,Category="Screen")
	void SetGameScreen(float x, float y);
	
	void FindServer(FString ServerName);
	
	
protected:
	
	IOnlineSessionPtr SessionInterface;
	
	void OnCreateSessionComplete(FName SessionName, bool WasSuccessful);
	
	void OnDestroySessionComplete(FName SessionName,bool WasSuccessful);
	
	void OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	
	bool CreateServerAfterDestroy;
	FString DestroyServerName;
	FString ServerNameToFind;
	FString CurrentRoomCode;
	FName MySessionName;
	FString ServerPath;
	
	void OnFindSessionComplete(bool WasSuccessful);
	
	TSharedPtr<FOnlineSessionSearch> SessionSearch;//查询会话对象
};
