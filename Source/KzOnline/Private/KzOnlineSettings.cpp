// Copyright 2026 kirzo

#include "KzOnlineSettings.h"

#define LOCTEXT_NAMESPACE "KzOnline"

UKzOnlineSettings::UKzOnlineSettings()
{
	ErrorTexts =
	{
		{ EKzOnlineErrorType::NoOnlineService, LOCTEXT("Error_NoOnlineService", "Online service unavailable") },
		{ EKzOnlineErrorType::Busy, LOCTEXT("Error_Busy", "Please wait") },
		{ EKzOnlineErrorType::HostFailed, LOCTEXT("Error_HostFailed", "Could not create the game") },
		{ EKzOnlineErrorType::SearchFailed, LOCTEXT("Error_SearchFailed", "Could not search for games") },
		{ EKzOnlineErrorType::JoinFailed, LOCTEXT("Error_JoinFailed", "Could not join the game") },
		{ EKzOnlineErrorType::SessionFull, LOCTEXT("Error_SessionFull", "The game is full") },
		{ EKzOnlineErrorType::SessionNotFound, LOCTEXT("Error_SessionNotFound", "The game no longer exists") },
		{ EKzOnlineErrorType::ConnectionFailed, LOCTEXT("Error_ConnectionFailed", "Could not connect to the host") },
		{ EKzOnlineErrorType::ConnectionLost, LOCTEXT("Error_ConnectionLost", "Lost connection to the host") },
		{ EKzOnlineErrorType::Rejected, LOCTEXT("Error_Rejected", "The host refused the connection") },
		{ EKzOnlineErrorType::NetworkError, LOCTEXT("Error_NetworkError", "Network error") },
		{ EKzOnlineErrorType::TravelFailed, LOCTEXT("Error_TravelFailed", "Could not load the map") }
	};

	PlayersFormat = LOCTEXT("PlayersFormat", "{Players}/{MaxPlayers}");
	PingFormat = LOCTEXT("PingFormat", "{Ping} ms");
}

#undef LOCTEXT_NAMESPACE
