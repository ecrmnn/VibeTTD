class SubwayTest extends AIInfo {
	function GetAuthor()      { return "OpenTTD NoAI Developers Team"; }
	function GetName()        { return "SubwayTest"; }
	function GetShortName()   { return "REGU"; }
	function GetDescription() { return "This runs tests for underground rail lines. On the same map the result should always be the same."; }
	function GetVersion()     { return 1; }
	function GetAPIVersion()  { return "17"; }
	function GetDate()        { return "2026-12-29"; }
	function CreateInstance() { return "SubwayTest"; }
	function UseAsRandomAI()  { return false; }
}

RegisterAI(SubwayTest());

