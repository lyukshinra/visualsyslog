//---------------------------------------------------------------------------
#include <vcl.h>
#pragma hdrstop

#include <DateUtils.hpp>

#include "cfg.h"
#include "syslog.h"
#include "server.h"

extern TMainCfg MainCfg;

static const char * const SyslogMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

//---------------------------------------------------------------------------
TSyslogMessage::TSyslogMessage()
{
  PRI = -1; // not exist
}
//---------------------------------------------------------------------------
void TSyslogMessage::Clear()
{
  SourceAddr = "";
  PRI = -1;
  Facility = "";
  Priority = "";
  RecvTime = "";
  DateStr = "";
  HostName = "";
  Tag = "";
  Msg = "";
}
//---------------------------------------------------------------------------
bool TSyslogMessage::FromStringSyslogd(char * p, int size, sockaddr_in * from_addr)
{
  RecvTime = "";
  if( from_addr )
  {
    RecvTime = FormatDateTime("yyyy-mm-dd hh:nn:ss", Now());
    SourceAddr = inet_ntoa(from_addr->sin_addr);
  }
  else
    SourceAddr = "";

  PRI = -1; // not exist
  if( *p == '<' )
  {
    for(int i=1; i<5 && p[i]; i++)
    {
      if( p[i] == '>' )
      {
        PRI = atoi(p+1);
        p += i + 1;
        break;
      }
      if( ! isdigit(p[i]) )
        break;
    }
  }
  if( PRI >= 0 )
  {
    // invalid facility number not allowed: message filtering mechanism will fail
    // replace invalid facility number by LOGALERT
    if( LOG_FAC(PRI) >= LOG_NFACILITIES )
      PRI = LOG_PRI(PRI) | LOG_LOGALERT;

    Facility = getcodetext(LOG_FAC(PRI) << 3, facilitynames);
    Priority = getcodetext(LOG_PRI(PRI), prioritynames);
  }

  if( IsValidSyslogDate(p) )
  {
    DateStr = String(p, 15);
    p += 16; // including space
  }
  else
  {
    // month names in english in compliance to syslog rfc
    TFormatSettings fs;
    GetLocaleFormatSettings(0x0409, fs); // usa
    DateStr = FormatDateTime("mmm dd hh:nn:ss", Now(), fs);
  }

  // try to find host name
  for(int i=0; i<255 && p[i]; i++)
  {
    if( p[i] == ' ' )
    {
      // found
      HostName = String(p, i);
      p += i + 1;
      break;
    }
    else if( p[i] == ':' || p[i] == '[' || p[i] == ']' )
    {
      // host name not exist - this is program name
      break;
    }
  }

  // try to find program name
  for(int i=0; i<(48+2) && p[i]; i++)
  {
    if( p[i] == ':' && p[i+1] == ' ' )
    {
      // found
      Tag = String(p, i);
      p += i + 2;
      break;
    }
  }

  // and now - process message
  // Replace all tabs by spaces,
  // cut all carriage returns and line feeds,
  // replace all chars 0..32 by '.'
  Msg = "";
  for(int i=0; p[i]; i++)
  {
    if( p[i] == '\t' || p[i] == '\n' )
      Msg += ' ';
    else if( p[i] == '\r' )
      ;
    else if( p[i] >= 0 && p[i] < 32 )
      Msg += '.';
    else
      Msg += p[i];
  }

  if( MainCfg.bReceiveUTF8 )
    Msg = Utf8ToAnsi(Msg);

  return true;
}
//---------------------------------------------------------------------------
AnsiString TSyslogMessage::ToString(void)
{
  return SourceAddr + '\t' + DateStr + '\t' + HostName + '\t' +
  ((PRI >= 0) ? (Facility + '\t' + Priority) : AnsiString('\t')) + '\t' +
  Tag + '\t' + Msg + (RecvTime.IsEmpty() ? String() : String('\t') + RecvTime) + CR;
}
//---------------------------------------------------------------------------
void TSyslogMessage::FromString(char * p, int len)
{
  // SourceAddr = String(p, int count) 5 time faster than
  // String SourceAddr += *p

  RecvTime = "";
  if( ! p || len <= 0 )
    return;
  if( ! *p )
    return;

  int i=0, c;

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  SourceAddr = String(p+i-c, c);
  if( i<len && p[i]=='\t' ) i++; // skip tab char

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  DateStr = String(p+i-c, c);
  if( i<len && p[i]=='\t' ) i++;

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  HostName = String(p+i-c, c);
  if( i<len && p[i]=='\t' ) i++;

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  Facility = String(p+i-c, c);
  if( i<len && p[i]=='\t' ) i++;

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  Priority = String(p+i-c, c);
  if( i<len && p[i]=='\t' ) i++;

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  Tag = String(p+i-c, c);
  if( i<len && p[i]=='\t' ) i++;

  for(c=0; i<len && p[i]!='\t'; i++,c++);
  Msg = String(p+i-c, c);

  // New records store reception time after the original seven fields.
  // Old records end at Msg, so their reception time remains empty.
  if( i < len && p[i]=='\t' )
  {
    i++;
    for(c=0; i<len && p[i]!='\t'; i++,c++);
    RecvTime = String(p+i-c, c);
  }

  // -1 if gettextcode nothing found
  PRI = gettextcode(Priority.c_str(), prioritynames);
  if( PRI >= 0 )
  {
    int i = gettextcode(Facility.c_str(), facilitynames);
    if( i >= 0 )
      PRI |= i;
  }
}
//---------------------------------------------------------------------------
/*
bool TSyslogMessage::SaveToFile(const String & file)
{
  TFile out(file, GENERIC_WRITE,
                  FILE_SHARE_READ | FILE_SHARE_WRITE,
                  OPEN_ALWAYS,
                  FILE_ATTRIBUTE_NORMAL);
  if( ! out )
    return false;
  out.ToEnd();

  return Save(out);
}
*/
/*
//---------------------------------------------------------------------------
bool TSyslogMessage::SaveToFile(TFile & out)
{
  out << ToString();
  return ! out.GetError();
}
*/
/*
//---------------------------------------------------------------------------
bool TSyslogMessage::SaveToFile(const String & file, TFile & out)
{
  if( ! out.IsOpen() )
  {
    out.Open(file, GENERIC_WRITE,
                   FILE_SHARE_READ | FILE_SHARE_WRITE,
                   OPEN_ALWAYS,
                   FILE_ATTRIBUTE_NORMAL);
    if( ! out )
      return false;
    out.ToEnd();
  }
  return Save(out);
}
*/
//---------------------------------------------------------------------------
String TSyslogMessage::GetRecvTimeText(void) const
{
  if( RecvTime.Length() != 19 )
    return RecvTime;

  int month = StrToIntDef(RecvTime.SubString(6, 2), 0);
  if( month < 1 || month > 12 )
    return RecvTime;

  String dayAndTime = RecvTime.SubString(9, 11);
  if( dayAndTime[1]=='0' )
    dayAndTime[1] = ' ';
  return String(SyslogMonths[month-1]) + " " + dayAndTime;
}
//---------------------------------------------------------------------------
String TSyslogMessage::GetTimeText(void) const
{
  int offset = MainCfg.TimeOffsetHours;
  if( offset == 0 || DateStr.Length() != 15 )
    return DateStr;

  if( DateStr[4]!=' ' || DateStr[7]!=' ' ||
      DateStr[10]!=':' || DateStr[13]!=':' )
    return DateStr;

  int month;
  for(month=1; month<=12; month++)
    if( DateStr.SubString(1, 3) == SyslogMonths[month-1] )
      break;
  if( month > 12 )
    return DateStr;

  int day = StrToIntDef(Trim(DateStr.SubString(5, 2)), -1);
  int hour = StrToIntDef(DateStr.SubString(8, 2), -1);
  int minute = StrToIntDef(DateStr.SubString(11, 2), -1);
  int second = StrToIntDef(DateStr.SubString(14, 2), -1);
  if( day < 1 || day > 31 || hour < 0 || hour > 23 ||
      minute < 0 || minute > 59 || second < 0 || second > 59 )
    return DateStr;

  // RFC 3164 dates have no year. Use the reception year when available.
  Word referenceYear, referenceMonth, referenceDay;
  DecodeDate(Now(), referenceYear, referenceMonth, referenceDay);
  if( RecvTime.Length() == 19 )
  {
    int savedYear = StrToIntDef(RecvTime.SubString(1, 4), 0);
    int savedMonth = StrToIntDef(RecvTime.SubString(6, 2), 0);
    if( savedYear > 1 && savedYear < 9999 && savedMonth >= 1 && savedMonth <= 12 )
    {
      referenceYear = savedYear;
      referenceMonth = savedMonth;
    }
  }

  Word year = referenceYear;
  if( referenceMonth==1 && month==12 )
    year--;
  else if( referenceMonth==12 && month==1 )
    year++;

  TDateTime date, time;
  if( ! TryEncodeDate(year, month, day, date) )
  {
    // February 29 is valid in a log from a leap year.
    if( month!=2 || day!=29 || ! TryEncodeDate(2000, month, day, date) )
      return DateStr;
  }
  if( ! TryEncodeTime(hour, minute, second, 0, time) )
    return DateStr;

  TDateTime shifted = IncHour(date + time, offset);
  Word shiftedYear, shiftedMonth, shiftedDay;
  Word shiftedHour, shiftedMinute, shiftedSecond, shiftedMSec;
  DecodeDate(shifted, shiftedYear, shiftedMonth, shiftedDay);
  DecodeTime(shifted, shiftedHour, shiftedMinute, shiftedSecond, shiftedMSec);
  return String().sprintf("%s %2d %02d:%02d:%02d", SyslogMonths[shiftedMonth-1],
                          shiftedDay, shiftedHour, shiftedMinute, shiftedSecond);
}
//---------------------------------------------------------------------------
String TSyslogMessage::ToStringClipboard(void)
{
  return
  GetRecvTimeText() + '\t' + GetTimeText() + '\t' + SourceAddr + '\t' + HostName + '\t' +
  ((PRI >= 0) ? (Facility + '\t' + Priority) : String('\t')) + '\t' +
  Tag + '\t' + Msg + CR;
}
//---------------------------------------------------------------------------
// {time} {ip} {host} {facility} {priority} {tag} {message}
String TSyslogMessage::Format(String fmt)
{
  int i;
  if( (i = fmt.Pos("{time}")) > 0 )
  {
    fmt.Delete(i, 6);
    fmt.Insert(DateStr, i);
  }
  if( (i = fmt.Pos("{ip}")) > 0 )
  {
    fmt.Delete(i, 4);
    fmt.Insert(SourceAddr, i);
  }
  if( (i = fmt.Pos("{host}")) > 0 )
  {
    fmt.Delete(i, 6);
    fmt.Insert(HostName, i);
  }
  if( (i = fmt.Pos("{facility}")) > 0 )
  {
    fmt.Delete(i, 10);
    fmt.Insert(Facility, i);
  }
  if( (i = fmt.Pos("{priority}")) > 0 )
  {
    fmt.Delete(i, 10);
    fmt.Insert(Priority, i);
  }
  if( (i = fmt.Pos("{tag}")) > 0 )
  {
    fmt.Delete(i, 5);
    fmt.Insert(Tag, i);
  }
  if( (i = fmt.Pos("{message}")) > 0 )
  {
    fmt.Delete(i, 9);
    fmt.Insert(Msg, i);
  }
  return fmt;
}
//---------------------------------------------------------------------------
// sample: "Sep  2 09:46:37"
bool IsValidSyslogDate(const char * p)
{
  int Month = 0;
  for(int i=0; i<12; i++)
  {
    if( strncmp(p, SyslogMonths[i], 3) == 0 )
      Month = i + 1;
  }
  if( Month == 0 )
    return false;
  p += 3;

  // space
  if( *p++ != ' ' )
    return false;

  // day
  if( *p != ' ' && ! isdigit(*p) )
    return false;
  if( ! isdigit(*(p+1)) )
    return false;
  p += 2;

  // space
  if( *p++ != ' ' )
    return false;

  // hour
  if( ! isdigit(*p) )
    return false;
  if( ! isdigit(*(p+1)) )
    return false;
  p += 2;

  // :
  if( *p++ != ':' )
    return false;

  // min
  if( ! isdigit(*p) )
    return false;
  if( ! isdigit(*(p+1)) )
    return false;
  p += 2;

  // :
  if( *p++ != ':' )
    return false;

  // sec
  if( ! isdigit(*p) )
    return false;
  if( ! isdigit(*(p+1)) )
    return false;
  p += 2;

  // space
  if( *p++ != ' ' )
    return false;

  return true;
}
//---------------------------------------------------------------------------
#pragma package(smart_init)
