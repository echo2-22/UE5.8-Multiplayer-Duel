// Fill out your copyright notice in the Description page of Project Settings.


#include "StartMenuWidget.h"

#include "OnlineSubSystem/MutiplayerSubsystem.h"


bool UStartMenuWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	// 拿到全局对象
	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance)
	{
		Subsystem =GetGameInstance()->GetSubsystem<UMutiplayerSubsystem>();
	
	}
	return true;
}

void UStartMenuWidget::OnCreateServerBtnClick(FString ServerName,FString ServerPath)
{
	if (!Subsystem) return;
	Subsystem->Print("Create Server");
	Subsystem->CreateServer(ServerName,ServerPath);
	
	
}

void UStartMenuWidget::OnJoinGameBtnClick(FString ServerName)
{
	if (!Subsystem) return;
	Subsystem->Print("Join Game");
	Subsystem->FindServer(ServerName);
	
}
