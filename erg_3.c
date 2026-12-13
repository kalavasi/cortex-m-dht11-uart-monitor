#include "platform.h"
#include <stdio.h>
#include <stdint.h>
#include "uart.h"
#include <string.h>
#include "queue.h"
#include "delay.h"
#include "timer.h"
#include "gpio.h"



typedef struct {
    uint8_t humidity_int;
    uint8_t humidity_dec;
    uint8_t temperature_int;
    uint8_t temperature_dec;
    uint8_t valid;  // 1 = checksum OK, 0 = ERROR
} DHT11_Data;//domi me ta dedomena tis teleutaias metrisis


//epexergazomaste ta dedomena tou sampling
DHT11_Data process_dht11_bits(int* bits, int size,int mode) {
  DHT11_Data result = {0};
	uint8_t data[5] = {0};  
	int i = 0;

		
		
		// prospername ta arxika 1 0 kai 1 oste na pame sto stadio pou stelnei xrisima data
				while (i < size && bits[i] == 1) i++;
		
				while (i < size && bits[i] == 0) i++;

				
				while (i < size && bits[i] == 1) i++;

				
		
    //epexergazomaste ta dedomena
    int bit_index = 0;  // deiktis gia kathe stoixeio tou pinaka
		
    while (i < size && bit_index < 40) {
        // prospername ta midenika
        while (i < size && bits[i] == 0) i++;

        // metrame ta 1 
        int pulse_len = 0;
        while (i < size && bits[i] == 1) {
            pulse_len++;
            i++;
        }

        // analoga me ton arithmo ton sinexomenon 1 kathorizoume an einai 1 i 0
        int logic_bit = 0;
        if (pulse_len >= 3 && pulse_len <= 5) {//gia 1
            logic_bit = 1;
        } else {//gia 0
            logic_bit = 0;
        }

        // gia kathe timi tou pinaka kano shift me 1 kai or me 1 i 0 gia 8 fores diladi osa einai ta bit kathe timis 
        data[bit_index / 8] <<= 1;
        data[bit_index / 8] |= logic_bit;
        bit_index++;
    }

		
		 // vazo tis times stin domi gia na tis xrisimopoiiso
    result.humidity_int = data[0];
    result.humidity_dec = data[1];
    result.temperature_int = data[2];
    result.temperature_dec = data[3];

		
		
		
    // ipologizo an to checksum einai iso me to checksum pou mou esteile to dht kai kano print analoga me to mode (pou allazei me to c apo uart) kai an eimai entaxei me to checksum
    char msg[64];
		uint8_t checksum = data[0] + data[1] + data[2] + data[3];
		if(mode==1 && checksum == data[4]){
    sprintf(msg, "Humidity: %d.%d %%\r\n", data[0], data[1]);
    uart_print(msg);
			
		}
		else if (mode==2 && checksum == data[4]){
    sprintf(msg, "Temperature: %d.%d C\r\n", data[2], data[3]);
    uart_print(msg);
			
		}
		else if (mode==3 && checksum == data[4]){
    sprintf(msg, "Humidity: %d.%d %%\r\nTemperature: %d.%d C\r\n", data[0], data[1],data[2],data[3]);
    uart_print(msg);
			
    }
     else {
        uart_print("Checksum ERROR\r\n");
			 
    }
		 return result;
}


//kanoume sampling ta dedomena tou dht kai ta vazoume se pinaka  
int* dht_sampling(){
					static int bits[300];
					timer_disable();//stamatame ta interrupts tou timer
					gpio_set_mode(PC_0,Output); 
					gpio_set(PC_0,0);//stelnoume sto dht 0 gia 18 ms oste na xekinisei na stelnei dedomena
					delay_ms(18);
					gpio_set_mode(PC_0,PullUp);//kano pullup kai perimeno times
					

					
					for (int i = 0; i < 300; i++) {
							bits[i] = gpio_get(PC_0);//perno times kathe 10 us kai tis vazo se pinaka
							delay_us(10);
					}
					return bits;
}







#define BUFF_SIZE 128 //read buffer length

Queue rx_queue; // Queue for storing received characters
volatile int corr_pass=1;//ginete 0 an mpei sostos kodikos
volatile int flag_a=0;//an patithei a b c kai d apo ton xristi
volatile int flag_b=0;
volatile int flag_c=0;
volatile int flag_d=0;
volatile int timeout_flag=2;//allazo ton xrono ektiposis an patithei a b i to koumpi 3 fores (default evala 2)
volatile int timer_flag=0;//auxanetai kata 1 kathe 1 sec me basi to timer_init
volatile int button_flag=0;//allazei se ena an patithei to button kai an xanapatithei ginetai 0
volatile int btn_count=0;//metraei poses fores patithike to button
volatile int commands=0;//ginetai 1 gia na leitourgisoyn oi entoles a b c d status afou mpei o kodikos 
volatile int aem_sum;//to athroisma ton dio teleutaion psifion aem
volatile int status_flag=0;//flag fia to status


int mode=1;//allazei apo 1 se 2 se 3 kathe fora pou patietai to c gia na allaxoun ta print
//gia to status
#define CMD_BUFFER_SIZE 100
char cmd_buffer[CMD_BUFFER_SIZE];
uint8_t cmd_index = 0;//edo apothikeuo tous xaraktires gia na do an einai status


// Interrupt Service Routine for UART receive
void uart_rx_isr(uint8_t rx) {
	
	
	// an exei mpei sosta o kodikos kai to aem
	if(commands==1){
		switch(rx){
			case 'a':flag_a=1;break;
			case 'b':flag_b=1;break;
			case 'c':flag_c=1;break;
			case 'd':flag_d=1;break;
		}
		//edo kano elegxo gia to status
			//an patiso to enter
        if (rx == '\r' || rx == '\n') {
            // elegxo an exo toulaxiston 6 psifia 
            if (cmd_index >= 6) {
                //elegxo tous teleutaious 6 xaraktires gia na do an einai status
                if (cmd_buffer[cmd_index - 6] == 's' &&
                    cmd_buffer[cmd_index - 5] == 't' &&
                    cmd_buffer[cmd_index - 4] == 'a' &&
                    cmd_buffer[cmd_index - 3] == 't' &&
                    cmd_buffer[cmd_index - 2] == 'u' &&
                    cmd_buffer[cmd_index - 1] == 's') {

                    // an einai status
                    status_flag=1;
                }
            }

            // Reset to index
            cmd_index = 0;
        } else {
            // an den exo patisei to enter vazo xaraktires sto buffer
            if (cmd_index < CMD_BUFFER_SIZE - 1) {
                cmd_buffer[cmd_index++] = rx;
            } else {
                // otan ginei overflow xoris enter kano reset ton index
                cmd_index = 0;
            }
        }

		
		
		
		
		
		
		
		
		
	} 
	
	if (rx >= 0x0 && rx <= 0x7F ){
		// Store the received character                  
		queue_enqueue(&rx_queue, rx);
		
	}
	
	
}

void button_isr(int status){
	button_flag=(button_flag==1) ? 0 : 1;//allagh apo 0 se 1
		btn_count++;// Aujhsh tou metrhth button count.
		
		if(btn_count%3){
			timeout_flag=aem_sum;
			//ginetai anagnosi me kathisterisi apo to aem kathe tria patimata
		}
		
		
}

void timer_irq_handler(){
		timer_flag++;//ayxanetai kathe deyterolepto
}


int main() {
	char password[]="p";//edo einai o kodikos
	int password_flag=0;//ginetai 1 gia sosto kodiko
	
	char msg[40];
	int t,h;//thermokrasia kai irgrasia apo tis times tis domis
	int alert_count=0;//tha ta exigiso parakato
	int new_alert=0;
	int new_panic=0;
	int panic_count=0;
	
	__enable_irq(); // Enable interrupts
	//touch sensor
	//PA_4
	gpio_set_callback(PA_4,button_isr);
	gpio_set_mode(PA_4,PullUp);
	gpio_set_trigger(PA_4,Rising);
	
	//led
	
	gpio_set_mode(PC_1,Output);
	
	timer_init(1000000);// 1sec
	timer_set_callback(timer_irq_handler);
	
	// Variables to help with UART read
	uint8_t rx_char = 0;
	char buff[BUFF_SIZE]; // The UART read string will be stored here
	uint32_t buff_index;
	
	// Initialize the receive queue and UART
	queue_init(&rx_queue, 128);
	uart_init(115200);
	uart_set_rx_callback(uart_rx_isr); // Set the UART receive callback function
	uart_enable(); // Enable UART module
	
	
	
	uart_print("\r\n");// Print newline
	
	while(1) {
		if (corr_pass==0){//an mpei sostos kodikos zitame to aem
			uart_print("AEM:");
				password_flag=1;
			}
		
		else{
		// Prompt the user to enter their full name
		uart_print("Password:");
		}
		buff_index = 0; // Reset buffer index
		
		do {
			// Wait until a character is received in the queue
			while (!queue_dequeue(&rx_queue, &rx_char))
				__WFI(); // Wait for Interrupt

			if (rx_char == 0x7F) { // Handle backspace character
				if (buff_index > 0) {
					buff_index--; // Move buffer index back
					uart_tx(rx_char); // Send backspace character to erase on terminal
				}
			} else {
				// Store and echo the received character back
				buff[buff_index++] = (char)rx_char; // Store character in buffer
				uart_tx(rx_char); // Echo character back to terminal
			}
		} while (rx_char != '\r' && buff_index < BUFF_SIZE); // Continue until Enter key or buffer full
		
		// Replace the last character with null terminator to make it a valid C string
		buff[buff_index - 1] = '\0';
		uart_print("\r\n"); // Print newline
		
		// Check if buffer overflow occurred
		if (buff_index >= BUFF_SIZE) {
			uart_print("Stop trying to overflow my buffer! I resent that!\r\n");
		}
		corr_pass=strcmp(buff,password);//elegxo an o kodikos einai sostos
		
		if (password_flag==1){//erxomaste edo an exoume dosei sosto kodiko kai aem
			uart_print("peribalontiko sistima\n\repiloges:\n\ra:auxisi sixnotitas kata 1\n\rb:meiosi sixnotitas\n\rc:enallagi thermokrasias/ygrasias/kai ta dio\n\rd:ektiposi teleyteon timon sistimatos\n\r");
			//apothikeyoume to aem edo
			int length=strlen(buff);
			int last_digit=buff[length-1]-'0';
			int second_last=buff[length-2]-'0';
			aem_sum=last_digit+second_last;
			aem_sum = (aem_sum < 2) ? 2 : (aem_sum > 10) ? 10 : aem_sum;
			break;
		
		}
		else if(password_flag==0 && corr_pass!=0){//gia lathos kodiko
			uart_print("wrong password\n\r");
		
		}
	}
	uart_print("success\n\r");
	commands=1;
	
	
	//analisi kai ektiposi 
	
while(1){
		
	
	
	
	//arxikopoisi kai sampling tou aisthitira	
				
				
				DHT11_Data data=process_dht11_bits(dht_sampling(), 300,mode);//perno 300 samples (ginetai kai ligotera)
				t=data.temperature_int;
				h=data.humidity_int;
	
				new_alert=1;//ginetai 1 otan pairno nea timi
				new_panic=1;//ginetai 1 otan pairno nea timi
	
		timer_enable();
		timer_flag=0;
			
		while(timer_flag<=timeout_flag){//elegxo ta flags mexri na ginei timeout meta kano nea metrisi 
			if (flag_a==1){
					flag_a=0;
					uart_print("a\n\r");//feedback ston xristi
				if(timeout_flag>=2){
						timeout_flag--;//afairo ena sec apo to timeout diladi ektipono grigorotera
					}
					
				}
			if (flag_b==1){
					flag_b=0;
					uart_print("b\n\r");
					if(timeout_flag<=10){
						timeout_flag++;//prostheto ena sec apo to timeout diladi ektipono pio arga
					}
				}
			if (flag_c==1){
					flag_c=0;
					uart_print("c\n\r");
					mode = (mode % 3) + 1;//1 2 kai 3 allazei to output
					}
			if (flag_d==1){
					flag_d=0;
					sprintf(msg,"%d C %d %%\n\r",t,h);//vgazei tis teleutaies times
					uart_print(msg);
					}
			if (button_flag==1){//mode B gia patimeno button
				
				
					if(t>25 || h>60){
						alert_count=5;
					}
					
					if (new_alert==1){//meiono tin timi 1 fora gia kathe metrisi an den ikanopoithei i pano sinthiki gia 5 metrisis stamataei to led
					alert_count--;
				}
					
					if(alert_count>0){
						
						gpio_set(PC_1,1);
						delay_ms(500);
						gpio_set(PC_1,0);
						delay_ms(500);
						new_alert=0;
				}
				
				}
				if(t>35 || h>80){//douleuei me paromoio tropo me to button
						if(new_panic==1){
						panic_count++;
							new_panic=0;
				}
					}
					if(panic_count==3){
						uart_print("software reset\n\r");
						NVIC_SystemReset();
				}
				
				if(status_flag==1){//an grapsei o xristis status kai enter
					status_flag=0;
					uart_print("status\n\r");
					char status_mode=(button_flag==0)?'A':'B';
					sprintf(msg,"Mode %c\n\r%d C %d %%\n\rbutton count=%d\n\r",status_mode,t,h,btn_count);
					uart_print(msg);
				}
				
				
	}			
	
}

}

























	

