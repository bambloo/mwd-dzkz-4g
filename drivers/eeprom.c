#include "eeprom.h"	
#include "stc8h.h"
#include "intrins.h"

 /**************************************************************************
 * 描  述 : 禁止访问ISP/IAP
 * 入  参 : 无
 * 返回值 : 无
 *************************************************************************/
void eeprom_disable(void)
{
	IAP_CONTR = 0x00;			//对ISP/IAP控制寄存器赋值，IAPEN位为0，禁止ISP/IAP操作
	IAP_CMD   = 0x00;			//清零ISP/IAP命令寄存器各位，去除ISP/IAP命令
	IAP_TRIG  = 0x00;			//清零ISP/IAP命令触发寄存器各位，防止ISP/IAP命令误触发
	IAP_ADDRH = 0x80;		  //ISP/IAP地址寄存器高8位赋值
	IAP_ADDRL = 0x00;		  //ISP/IAP地址寄存器低8位赋值，指向非EEPROM区，防止误操作
}

/***************************************************************************
 * 描  述 : 从指定EEPROM首地址读出n个字节放指定的缓冲
 * 入  参 : EE_address:  读出EEPROM的首地址
            DataAddress: 读出数据放缓冲的首地址
            number:      读出的字节长度
 * 返回值 : 无
 **************************************************************************/
void eeprom_read(char *dst, unsigned int src,  unsigned int n)
{
	
	EA = 0;		                  //禁止总中断
	IAP_CONTR |= 0x80;          //IAPEN位置0，允许ISP/IAP操作
	IAP_CONTR |= 0x03;          //WT0和WT1位置1，用于设置CPU等待时间
	IAP_CONTR &= 0xFB;          //WT2位置0，用于设置CPU等待时间
	IAP_TPS = 11;               //由系统时钟决定
	IAP_CMD = 0x01;             //MS0位置1，MS1位置0，对ISP/IAP进行字节读操作
	do
	{
		IAP_ADDRH = src / 256;		//ISP/IAP地址寄存器高8位赋值
		IAP_ADDRL = src % 256;		//ISP/IAP地址寄存器低8位赋值
		IAP_TRIG = 0x5A;							  //ISP/IAP命令触发寄赋值为5AH
		IAP_TRIG = 0xA5;								//ISP/IAP命令触发寄赋值为A5H											
		_nop_();          						  //空命令
		*dst = IAP_DATA;			  //读出ISP/IAP数据寄存器的值送往指定缓存
		src++;
		dst++;
	}while(--n);
	eeprom_disable();             //禁止访问ISP/IAP
	EA = 1;		                    //开启总中断
}

/***************************************************************************
 * 描  述 : 把指定地址的EEPROM扇区擦除
 * 入  参 : EE_address:  读出EEPROM的首地址
            DataAddress: 读出数据放缓冲的首地址.
            number:      读出的字节长度.
 * 返回值 : 无
 **************************************************************************/
void eeprom_erase(unsigned int EE_address)
{
	EA = 0;		                      //禁止总中断
	IAP_ADDRH = EE_address / 256;		//ISP/IAP地址寄存器高8位赋值
	IAP_ADDRL = EE_address % 256;		//ISP/IAP地址寄存器低8位赋值
	IAP_CONTR |= 0x80;              //IAPEN位置0，允许ISP/IAP操作
	IAP_CONTR |= 0x03;              //WT0和WT1位置1，用于设置CPU等待时间
	IAP_CONTR &= 0xFB;              //WT2位置0，用于设置CPU等待时间
	IAP_TPS = 11;                   //由系统时钟决定
	IAP_CMD = 0x03;                 //MS0位置1，MS1位置1，对ISP/IAP进行扇区擦除操作
	IAP_TRIG = 0x5A;							  //ISP/IAP命令触发寄赋值为5AH
  IAP_TRIG = 0xA5;								//ISP/IAP命令触发寄赋值为A5H											
	_nop_();          						  //空命令
	eeprom_disable();               //禁止访问ISP/IAP
	EA = 1;		                      //重新允许中断
}

/***************************************************************************
 * 描  述 : 从指定EEPROM首地址读出n个字节放指定的缓冲
 * 入  参 : EE_address:  写入EEPROM的首地址
            DataAddress: 写入源数据的缓冲的首地址
            number:      写入的字节长度
 * 返回值 : 无
 **************************************************************************/
void eeprom_write(unsigned int dst, char *src,unsigned int n)
{
	EA = 0;		                  //禁止总中断
	IAP_CONTR |= 0x80;          //IAPEN位置0，允许ISP/IAP操作
	IAP_CONTR |= 0x03;          //WT0和WT1位置1，用于设置CPU等待时间
	IAP_CONTR &= 0xFB;          //WT2位置0，用于设置CPU等待时间
	IAP_TPS = 11;               //由系统时钟决定
	IAP_CMD = 0x02;             //MS0位置0，MS1位置1，对ISP/IAP进行字节写操作
	do
	{
		IAP_ADDRH = dst / 256;		//ISP/IAP地址寄存器高8位赋值
		IAP_ADDRL = dst % 256;		//ISP/IAP地址寄存器低8位赋值
		IAP_DATA = *src;			  //将指定缓存数据送往ISP/IAP数据寄存器
		IAP_TRIG = 0x5A;							  //ISP/IAP命令触发寄赋值为5AH
		IAP_TRIG = 0xA5;								//ISP/IAP命令触发寄赋值为A5H											
		_nop_();          						  //空命令
		dst++;
		src++;
	}while(--n);
	eeprom_disable();             //禁止访问ISP/IAP
	EA = 1;		                    //开启总中断
}

/*********************************END FILE********************************************/	

